# file: assert_probes.ps1
#
# Falsifies every probe in tests/Core/AssertProbeTest.cpp.
#
# Each probe claims that one assertion fires when its invariant is broken. A
# green run of the probes cannot establish that: it shows the process died with
# the right text on stderr, and an assertion that was never there at all would
# also leave the suite green if nothing else in the tree happened to reach it.
# This deletes the targeted assertion, rebuilds, runs that probe alone and
# expects it to FAIL. A probe that still passes without its assertion is
# measuring something other than the assertion.
#
# The source is restored from the bytes read before the edit, and a recovery
# copy is written to disk first: a build that is killed never reaches the
# restore, and a repository left with a deleted assertion is worse than no
# measurement. A leftover recovery file is restored at startup.
#
# Run it, from the repository root:
#
#     powershell -NoProfile -ExecutionPolicy Bypass -File tests/assert_probes.ps1
#
#     baseline builds and all probes pass; each one is falsified below
#
#       WearingNothingAborts          FALSIFIED - the probe fails without its assertion
#       ...
#     6 of 6 probes falsified
#
# It rebuilds test_exe once per probe, so it takes minutes rather than seconds.
# Run it when a probe is added, when one of the targeted assertions is touched,
# and before trusting a green probe run for anything.

# -RecoverOnly restores an interrupted run's sources and stops, without building
# anything. It exists so the recovery path can be exercised in a second rather
# than only by killing a real run.
param([switch]$RecoverOnly)

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "build/bin/Debug/test_exe.exe"

# Each probe names the assertion it claims to exercise. The anchor is matched
# against runs of whole lines, with whitespace removed from both, so an
# assertion the formatter wrapped still matches. A probe whose anchor does not
# match exactly one run is skipped and reported - a vacuous deletion would
# report the probe as falsified while changing nothing.
#
# Falsified 2026-10-22 by calling Get-AnchorRuns on the text in memory: an
# anchor edited to match no line gave 0 runs, and an assertion's lines copied
# in again beside it gave 2, so both are skipped rather than deleted.
$probes = @(
    @{
        test   = "AssertProbeDeathTest.TakingDamageWithNoFloatingTextAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(ctx.floatingText && "take_damage_hit_points: damage was taken with no floating text to show it");'
    },
    @{
        test   = "AssertProbeDeathTest.AMimicBuiltWithNoItemRegistryAborts"
        file   = "src/AiMimic.cpp"
        anchor = 'assert(ctx.itemRegistry && "AiMimic::on_created: called without an itemRegistry");'
    },
    @{
        test   = "AssertProbeDeathTest.AskingTheWeaponTableForSomethingThatIsNotAWeaponAborts"
        file   = "src/WeaponDamageRegistry.cpp"
        anchor = 'assert(found != weaponDamageMap.end() && "get_damage_info: asked for a key the weapon table has no damage of its own for");'
    },
    @{
        test   = "AssertProbeDeathTest.WearingNothingAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(item && "Creature::wear called with no item");'
    },
    @{
        test   = "AssertProbeDeathTest.WearingIntoASlotTheBodyLacksAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(has_slot(slot) && "Creature::wear called with a slot this body does not have");'
    },
    @{
        test   = "AssertProbeDeathTest.WearingASecondItemInOneSlotAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(!is_slot_occupied(slot) && "Creature::wear called with a slot that already holds an item");'
    },
    @{
        test   = "AssertProbeDeathTest.HitDiceAtZeroAbort"
        file   = "src/Creature.cpp"
        anchor = 'assert(hitPoints > 0 && "Creature::set_hit_dice called with a roll at or below zero");'
    },
    @{
        test   = "AssertProbeDeathTest.TakingFireAsAPlainTotalAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(damageType != DamageType::FIRE && damageType != DamageType::COLD && "Creature::take_damage: fire and cold arrive as ResistedDamage from DamageResolver::reduce_dice");'
    },
    @{
        test   = "AssertProbeDeathTest.BuildingAMonsterWithNoBodyPlanRegistryAborts"
        file   = "src/MonsterCreator.cpp"
        anchor = 'assert(ctx.bodyPlanRegistry && "MonsterCreator::create called without a bodyPlanRegistry");'
    },
    @{
        test   = "AssertProbeDeathTest.BuildingAMonsterWithNoContentRegistryAborts"
        file   = "src/MonsterCreator.cpp"
        anchor = 'assert(ctx.contentRegistry && "MonsterCreator::create called without a contentRegistry");'
    },
    @{
        test   = "AssertProbeDeathTest.AShopkeeperBuiltWithNoLevelManagerAborts"
        file   = "src/AiShopkeeper.cpp"
        anchor = 'assert(ctx.levelManager && "AiShopkeeper::on_created: called without a levelManager");'
    },
    @{
        test   = "AssertProbeDeathTest.KillingACreatureWithNoPlayerInContextAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(ctx.player() != nullptr && "Creature::award_kill_to_player requires a live player in context");'
    },
    @{
        test   = "AssertProbeDeathTest.CastingWithoutACallbackAborts"
        file   = "src/SpellSystem.cpp"
        anchor = 'assert(onCastComplete && "cast_spell_by_key requires a callback");'
    },
    @{
        test   = "AssertProbeDeathTest.RegeneratingBeforeARoundHasRunAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(roundsElapsed > 0 && "Creature::regenerate_from_constitution called before a round has run");'
    },
    @{
        test   = "AssertProbeDeathTest.RegeneratingFromARingBeforeARoundHasRunAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(roundsElapsed > 0 && "Creature::regenerate_from_ring called before a round has run");'
    },
    @{
        test   = "AssertProbeDeathTest.RegeneratingWithMoreFireAndAcidThanDamageAborts"
        file   = "src/HealthPool.cpp"
        anchor = 'assert(unregenerableDamage <= hpMax - hp && "HealthPool::regenerate: more fire and acid damage than damage");'
    },
    @{
        test   = "AssertProbeDeathTest.AttackingWithNoStrengthAborts"
        file   = "src/Attacker.cpp"
        anchor = 'assert(owner.get_strength() > 0 && "attacked with no Strength");'
    },
    @{
        test   = "AssertProbeDeathTest.DroppingAPackHoldingNothingAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(std::ranges::none_of(inventoryData.items, is_nothing) && "a pack holds nothing where an item should be");'
    },
    @{
        test   = "AssertProbeDeathTest.TurningWithANullInTheCreatureListAborts"
        file   = "src/TurnUndead.cpp"
        anchor = 'assert(creature && "turn_undead: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.SleepingWithANullInTheCreatureListAborts"
        file   = "src/SpellSystem.cpp"
        anchor = 'assert(creature && "cast_sleep: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.LoadingAPlayerRecordMissingItsHealthPoolAborts"
        file   = "src/Player.cpp"
        anchor = 'assert(healthPool && armorClass && experienceReward && attacker && controller && "Player::load finished with a player the game cannot run");'
    },
    @{
        test   = "AssertProbeDeathTest.BurstingAFireballWithANullInTheCreatureListAborts"
        file   = "src/SpellSystem.cpp"
        anchor = 'assert(creature && "burst_fireball: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.BurstingAFireballWithNoPlayerAborts"
        file   = "src/SpellSystem.cpp"
        anchor = 'assert(player && "burst_fireball: called without a player");'
    },
    @{
        test   = "AssertProbeDeathTest.CastingMagicMissileWithANullInTheCreatureListAborts"
        file   = "src/SpellSystem.cpp"
        anchor = 'assert(creature && "cast_magic_missile: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.CastingHoldPersonWithANullInTheCreatureListAborts"
        file   = "src/SpellSystem.cpp"
        anchor = 'assert(creature && "cast_hold_person: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.SavingAnInventoryHoldingANullAborts"
        file   = "src/InventoryOperations.h"
        anchor = 'assert(item && "save_inventory: inventory holds a null where an item should be");'
    },
    @{
        test   = "AssertProbeDeathTest.IdentifyingAPackHoldingANullAborts"
        file   = "src/Pickable.cpp"
        anchor = 'assert(item && "identify scroll: the pack holds a null where an item should be");'
    },
    @{
        test   = "AssertProbeDeathTest.FindingADecorationWithANullInTheListAborts"
        file   = "src/Map.cpp"
        anchor = 'assert(decoration && "find_decoration_at: the decoration list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.FindingADecorationWithNoListAborts"
        file   = "src/Map.cpp"
        anchor = 'assert(ctx.decorations && "Map::find_decoration_at: called without decorations");'
    },
    @{
        test   = "AssertProbeDeathTest.AnEquipmentEntryBuiltWithNoItemAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(item && "an equipment slot is built around the item in it");'
    },
    @{
        test   = "AssertProbeDeathTest.RestingWithANullInTheCreatureListAborts"
        file   = "src/Player.cpp"
        anchor = 'assert(creature && "Player::rest: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.AcquiringATargetWithANullInTheCreatureListAborts"
        file   = "src/TargetingSystem.cpp"
        anchor = 'assert(creature && "target_auto_nearest: creatures list holds a null entry");'
    },
    @{
        test   = "AssertProbeDeathTest.SteppingOntoAFloorHoldingANullAborts"
        file   = "src/PlayerController.cpp"
        anchor = 'assert(floorItem && "look_on_floor: the floor holds a null where an item should be");'
    },
    @{
        test   = "AssertProbeDeathTest.OpeningTheSellMenuOnACreatureWithNoShopAborts"
        file   = "src/MenuSell.cpp"
        anchor = 'assert(shopkeeper.shop && "MenuSell opened on a creature with no shop");'
    },
    @{
        test   = "AssertProbeDeathTest.OpeningARoomWithALockedDoorOnItsFloorAborts"
        file   = "src/Map.cpp"
        anchor = 'assert(!room.contains(col, row) && "open_all_room_doors: a locked door inside a room''s floor");'
    },
    @{
        test   = "AssertProbeDeathTest.MarkingAnUnlockedDoorAsResistedAborts"
        file   = "src/Map.cpp"
        anchor = 'assert(doorState == DoorState::CLOSED_LOCKED && "Map::mark_resisted_forcing: the door is not locked, or has already resisted");'
    },
    @{
        test   = "AssertProbeDeathTest.MarkingAFailedPickOnAnUnlockedDoorAborts"
        file   = "src/Map.cpp"
        anchor = 'assert(is_door_locked(pos) && "Map::mark_lock_pick_failed: the door is not locked");'
    },
    @{
        test   = "AssertProbeDeathTest.MarkingAFailedPickAtALevelNotHigherAborts"
        file   = "src/Map.cpp"
        anchor = 'assert(level > tile.lockPickFailedAtLevel && "Map::mark_lock_pick_failed: the level is not higher than the one recorded");'
    },
    @{
        test   = "AssertProbeDeathTest.OpeningAFrameInsideAnOpenFrameAborts"
        file   = "src/Renderer.cpp"
        anchor = 'assert(!frameOpen && "begin_frame: a frame is already open");'
    },
    @{
        test   = "AssertProbeDeathTest.ClosingAFrameThatIsNotOpenAborts"
        file   = "src/Renderer.cpp"
        anchor = 'assert(frameOpen && "end_frame: no frame is open");'
    },
    @{
        test   = "AssertProbeDeathTest.AskingTheSizeOfASheetNobodyLoadedAborts"
        file   = "src/Renderer.cpp"
        anchor = 'assert(sheet_is_loaded(sheet) && "Renderer::loaded_sheet: the sheet was never loaded");'
    },
    @{
        test   = "AssertProbeDeathTest.DrawingAFrameBeforeItsArtIsLoadedAborts"
        file   = "src/Renderer.cpp"
        anchor = 'assert(sheetsLoaded && "Renderer::draw_frame called before sheets are loaded");'
    },
    @{
        test   = "AssertProbeDeathTest.ShadingAPanelSmallerThanItsShadowAborts"
        file   = "src/PanelDrawing.cpp"
        anchor = 'assert(width >= SHADOW_DEPTH && height >= SHADOW_DEPTH && "draw_panel_shadow: the opening is smaller than the shadow");'
    },
    @{
        test   = "AssertProbeDeathTest.ATitlesPlateWiderThanTheBeamAborts"
        file   = "src/PanelDrawing.cpp"
        anchor = 'assert(plateWidth <= panelWidth - 2 * GUI_FRAME_RULE_WIDTH && "draw_panel_title: the plate is wider than the top beam");'
    },
    @{
        test   = "AssertProbeDeathTest.LoadingASheetWithNoFileOfItsOwnAborts"
        file   = "src/Renderer.cpp"
        anchor = 'assert(source != sheet_sources::ALL.end() && "Renderer::load_tile_sheet: the sheet has no file of its own");'
    },
    @{
        test   = "AssertProbeDeathTest.ARoundWithNoPlayerAborts"
        file   = "src/GameLoopCoordinator.cpp"
        anchor = 'assert(ctx.player() && "GameLoopCoordinator::update: called without a player");'
    },
    @{
        test   = "AssertProbeDeathTest.ALostRunWithALivingPlayerAborts"
        file   = "src/GameLoopCoordinator.cpp"
        anchor = 'assert(ctx.player()->is_dead() && "open_end_of_run_screen: the run is lost while the player still has hit points");'
    },
    @{
        test   = "AssertProbeDeathTest.OpeningAnEndScreenOnARunThatHasNotEndedAborts"
        file   = "src/GameLoopCoordinator.cpp"
        anchor = 'assert(false && "open_end_of_run_screen: the run has not ended");'
    },
    @{
        test   = "AssertProbeDeathTest.ReadingTheCurrentRowOfAnEmptyListAborts"
        file   = "src/ListCursor.cpp"
        anchor = 'assert(!is_empty() && "current_row: the list is empty");'
    },
    @{
        test   = "AssertProbeDeathTest.MovingDownFromTheLastRowAborts"
        file   = "src/ListCursor.cpp"
        anchor = 'assert(can_move_down() && "move_down: the cursor cannot move down");'
    },
    @{
        test   = "AssertProbeDeathTest.SelectingARowPastTheEndAborts"
        file   = "src/ListCursor.cpp"
        anchor = 'assert(row < rowCount && "select: the row is past the end of the list");'
    },
    @{
        test   = "AssertProbeDeathTest.SteppingAValueAboveItsBoundAborts"
        file   = "src/ListCursor.cpp"
        anchor = 'assert(value <= highest && "step_within: value is above its own bound");'
    },
    @{
        test   = "AssertProbeDeathTest.CountingRowsOfNoHeightAborts"
        file   = "src/ListCursor.cpp"
        anchor = 'assert(rowHeight > 0 && "whole_rows_within: a row has no height");'
    },
    @{
        test   = "AssertProbeDeathTest.ACanvasGridOfNoCellSizeAborts"
        file   = "src/RoomEditor.cpp"
        anchor = 'assert(tileSize > 0 && "CanvasGrid: a cell has no size");'
    },
    @{
        test   = "AssertProbeDeathTest.UpdatingAConstitutionBonusWithNoDataManagerAborts"
        file   = "src/Creature.cpp"
        anchor = 'assert(ctx.dataManager && "Creature::update_constitution_bonus: called without a dataManager");'
    },
    @{
        test   = "AssertProbeDeathTest.ChangingABuiltinSpellsEffectAborts"
        file   = "src/SpellRegistry.cpp"
        anchor = 'assert(isEffectKept && "SpellRegistry::set_by_key: a builtin spell''s effect is fixed");'
    }
    @{
        test   = "AssertProbeDeathTest.ARowWithNoLineHeightAborts"
        file   = "src/RecordEditor.h"
        anchor = 'assert(lineHeight > 0 && "EditorLayout::row_height: no line height");'
    }
    @{
        test   = "AssertProbeDeathTest.ABodyWithNoLineHeightAborts"
        file   = "src/RecordEditor.h"
        anchor = 'assert(lineHeight > 0 && "EditorLayout::body_height: no line height");'
    }
)

function Get-BytesHash($bytes)
{
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($bytes)) }
    finally { $sha.Dispose() }
}

# Writes bytes, retrying a locked file a few times before giving up, and confirms what
# landed by hash rather than by length - a same-length corruption passed the old check.
# The lock this exists for is transient: an editor, an indexer, antivirus. A lock held
# by a second session running a sweep in this checkout is not transient and no retry
# fixes it, so the attempts are few and the failure is still loud.
function Set-FileBytes($path, $bytes)
{
    $wanted = Get-BytesHash $bytes
    foreach ($attempt in 1..5)
    {
        try
        {
            [IO.File]::WriteAllBytes($path, $bytes)
            if ((Get-BytesHash ([IO.File]::ReadAllBytes($path))) -eq $wanted)
            {
                return $true
            }
        }
        catch
        {
            if ($attempt -eq 1)
            {
                Write-Host "  waiting on a lock: $path"
            }
        }
        Start-Sleep -Milliseconds 400
    }
    return $false
}

# Every run of consecutive lines, starting on a non-blank one, whose text with
# all whitespace removed is the anchor with all whitespace removed. Each run is
# returned as its first and last line index.
function Get-AnchorRuns($lines, $anchor)
{
    $wanted = $anchor -replace '\s', ''
    $squashed = @($lines | ForEach-Object { $_ -replace '\s', '' })
    $runs = @()
    for ($start = 0; $start -lt $squashed.Count; $start++)
    {
        # A run can only begin on a line that begins the anchor.
        $line = $squashed[$start]
        $ordinal = [StringComparison]::Ordinal
        if ($line -eq '' -or -not $wanted.StartsWith($line, $ordinal))
        {
            continue
        }
        $joined = ''
        for ($end = $start; $end -lt $squashed.Count; $end++)
        {
            $joined += $squashed[$end]
            if ($joined.Length -ge $wanted.Length)
            {
                if ($joined -ceq $wanted)
                {
                    $runs += , @($start, $end)
                }
                break
            }
        }
    }
    return , $runs
}

function Get-RecoveryPath($sourcePath)
{
    return "$sourcePath.assert_probe_recovery"
}

# A previous run that was killed mid-build leaves the source without its
# assertion. Put it back before measuring anything.
foreach ($probe in ($probes | ForEach-Object { $_.file } | Sort-Object -Unique))
{
    $sourcePath = Join-Path $root $probe
    $recovery = Get-RecoveryPath $sourcePath
    if (Test-Path $recovery)
    {
        [IO.File]::WriteAllBytes($sourcePath, [IO.File]::ReadAllBytes($recovery))
        Remove-Item $recovery -Force
        Write-Host "recovered $probe from an interrupted run"
    }
}

if ($RecoverOnly)
{
    exit 0
}

function Invoke-Build
{
    $output = & cmake --build (Join-Path $root "build") --config Debug --target test_exe 2>&1 | Out-String
    return @{ ok = ($LASTEXITCODE -eq 0); output = $output }
}

function Invoke-Probe($testName)
{
    Push-Location (Split-Path $exe -Parent)
    $null = & $exe "--gtest_filter=$testName" 2>&1 | Out-String
    $code = $LASTEXITCODE
    Pop-Location
    return $code
}

# The unmutated tree, built and run exactly as every falsification will be.
# Without this a broken build reads as every probe falsified, and a harness that
# measures nothing is indistinguishable from one that measured everything.
Write-Host "baseline: building and running all probes"
$build = Invoke-Build
if (-not $build.ok)
{
    Write-Host "BASELINE DOES NOT BUILD - every probe would read as falsified. Stopping."
    Write-Host $build.output
    exit 1
}
if ((Invoke-Probe "AssertProbeDeathTest.*") -ne 0)
{
    Write-Host "BASELINE PROBES FAIL - a falsification would mean nothing. Stopping."
    exit 1
}
Write-Host "baseline builds and all probes pass; each one is falsified below`n"

$falsified = 0
foreach ($probe in $probes)
{
    $sourcePath = Join-Path $root $probe.file
    $originalBytes = [IO.File]::ReadAllBytes($sourcePath)
    $text = [Text.Encoding]::UTF8.GetString($originalBytes)

    # Whole lines, so a deletion cannot leave half an expression behind.
    $lines = $text -split "`n"
    $runs = Get-AnchorRuns $lines $probe.anchor
    if ($runs.Count -ne 1)
    {
        Write-Host ("  {0,-52} ANCHOR MATCHED {1} RUNS - deletion would be vacuous" -f $probe.test.Replace("AssertProbeDeathTest.", ""), $runs.Count)
        continue
    }

    $first = $runs[0][0]
    $last = $runs[0][1]
    $kept = @(
        0..($lines.Count - 1) |
            Where-Object { $_ -lt $first -or $_ -gt $last } |
            ForEach-Object { $lines[$_] })
    $recovery = Get-RecoveryPath $sourcePath
    [IO.File]::WriteAllBytes($recovery, $originalBytes)
    if (-not (Set-FileBytes $sourcePath ([Text.Encoding]::UTF8.GetBytes(($kept -join "`n")))))
    {
        Write-Host "COULD NOT DELETE THE ASSERTION in $($probe.file) - recovery copy is at $recovery. Stopping."
        exit 1
    }

    $build = Invoke-Build
    if ($build.ok)
    {
        $code = Invoke-Probe $probe.test
    }

    # Restored before the verdict is printed, so an unreadable verdict still
    # leaves the tree intact.
    if (-not (Set-FileBytes $sourcePath $originalBytes))
    {
        Write-Host "RESTORE FAILED for $($probe.file) - recovery copy is at $recovery. Stopping."
        exit 1
    }
    Remove-Item $recovery -Force

    $label = $probe.test.Replace("AssertProbeDeathTest.", "")
    if (-not $build.ok)
    {
        Write-Host ("  {0,-52} FALSIFIED by the compiler" -f $label)
        $falsified++
    }
    elseif ($code -ne 0)
    {
        Write-Host ("  {0,-52} FALSIFIED - the probe fails without its assertion" -f $label)
        $falsified++
    }
    else
    {
        Write-Host ("  {0,-52} STILL PASSES without its assertion - it proves nothing" -f $label)
    }
}

# The tree is rebuilt whole, so the next ordinary test run is not against a
# binary built from a deleted assertion.
$null = Invoke-Build
Write-Host ("`n{0} of {1} probes falsified" -f $falsified, $probes.Count)
