cmake_minimum_required(VERSION 3.13...3.21)

project(C++RogueLike_Tests)

# Set C++ standard to match main project
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find required packages
find_package(GTest CONFIG REQUIRED)
find_package(raylib CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

# Include directories from main project
include_directories(
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/src
)

# Test source files - explicitly listed
set(TEST_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/test_main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/AssertProbeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/PathsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/StartupStepsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/TempTestPathTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Utils/UniqueIdTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Utils/PanelRowGeometryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Utils/HudReserveGeometryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Utils/BarSheetGeometryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/GameContextWiringTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/AbilityTableLoadingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Utils/Vector2DTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Random/DiceExprTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/DamageInfoTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/WeaponDamageRegistryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/AttackKindTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/AttackRateTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/AttackRollTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/TurnScheduleTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/PlayerActionCostTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/PotionOfSpeedTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/LifespanTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CharacterAgeingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/AttackStrengthTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/AttackerTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/FacingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/PlayerMotionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/WornResistanceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/SavingThrowTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/TypedAttackResistanceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/ItemCreatorTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/ContentRegistryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/ItemRegistryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/ItemAppearanceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/BootsAndCloaksTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/ItemTileAgreementTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterCreatorTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterRegistryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterEquipmentTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterRoundTripTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterNameTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterSizeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterIntelligenceRatingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterPoisonTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterStrengthTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterDamageDiceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterAbilityScoresTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterHitDiceCountsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/SpiderStatBlockTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterBehaviourDataTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/DragonStatBlockTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterConstitutionTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterStrengthTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterDexterityTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterIntelligenceTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterWisdomTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterCharismaTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/ItemRoundTripTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/EnhancedRulesLoadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/TreasureGoldTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/ItemSpawnTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/EnhancedFloorItemTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Factories/MonsterSpawnTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/BuffStateTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/NewcomerPaceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InvisibilitySpellTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/AdventurerLayerTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/BestiarySheetTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/FighterSheetTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DungeonSheetTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CastGestureTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RingInvisibilityTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/PotionDurationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ScrollDurationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/PotionHealingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/LevelLoadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/RangedShotTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/LevelUpHitDieTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/LevelUpSystemTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ShopKeeperSerializationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ShopNameTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ShopStockLevelTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ShopTransactionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EnhancementSystemTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CreatureSerializationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CreatureRecordSaveTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CorpseRecordTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ItemSerializationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ItemNameTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ItemNameMessageTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/BehaviorRecordTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PlayerConfusionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PlayerSerializationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PickableAcBonusTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/IdentifyScrollTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PlayerDeathTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PlayerRestTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PlayerVirtualInterfaceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/AiMimicTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/AttackTargetTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/RangedDrawTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/SanctuaryPursuitTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/UnableToActTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/MonsterWaterAvoidanceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/MonsterMovementTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/MonsterSearchTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/AiRangedRoundTripTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Ai/AiRecordRefusalTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/DecorationLookupTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/DijkstraTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/DungeonConnectivityTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/RoomShapeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/MapTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/MapDoorPersistenceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/AmuletPlacementTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/TrapSpawnTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/TeleportLandingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/DoorLockingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/RoomDoorsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/PathfindingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/FovMapTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/TorchSightTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/DarknessTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/WaterSpawnTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/FullDungeonSpawnTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/MonsterArrivalTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/EncounterPlannerTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/TreasureRoomTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/WaterMovementTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Map/DescribeTileTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/EquipmentStatBonusTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/AttitudeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/AwarenessTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CreatureSightTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/AlignmentTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/BodyPlanTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/EquipmentStorageTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/ProtectionFromEvilTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/TurningTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/TurnUndeadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/EquipHandTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/WebTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/HelmCommandWordTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/HelmRechargeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/ActorLoadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/MonsterFeatureEntryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/TrapDamageTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/TrapSerializationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/WornEffectPersistenceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/FloorStackPickupTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/CorpsePickupEntryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/WornSlotTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/BuffTypeEncodingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CodecRoundTripTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DataFileRoundTripTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EnumCycleTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ListCursorTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/PrefabListRowsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CanvasGridTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DurationWordingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/PrefabLibraryLoadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/PaletteTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RoomEditorPaletteTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RoomPickerSheetsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/TileConfigLoadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EnumLoadRefusalTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/TypedSizeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/MutationPlanTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/MenuPointerTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InventoryContextActionsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InventoryTabsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ItemRowTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CreatureScheduleTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DurationScheduleTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RoundUpkeepTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ItemWeightTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellCodecRoundTripTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/HitPointProgressionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CharacterSheetTextTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/StrengthLineTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DrowningTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/Thac0ProgressionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/TileDefinitionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CostOverlayTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/WoundedSleeperTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SleepSpellTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/WordingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CreatureNamingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/HeadlessRendererTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InterfaceFontTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InterfaceZoomTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/KeyHintsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/PanelDrawingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/HudColumnsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/FrameBoundaryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/MenuStackTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RunOutcomeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RunEndTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SellMenuTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InventoryCloseAfterUseTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InventoryScrollTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ControlsMenuTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/FireballDamageTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ConstitutionTrackerTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/StartingHitPointsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ConstitutionRegenerationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/RingEffectsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/RingOfProtectionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/MonsterStrikeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/SpiderVenomTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/HairySpiderVenomTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PoisonOnsetTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/RangedWeaponTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/RaceDisplayNameTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ClassDisplayNameTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CarryCapacityTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CarryWeightTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/AbilityAllocationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/AbilityAllocationTextTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ThiefSkillAllocationTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ThiefSkillKeyTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ThiefSkillsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/ThiefSkillCharacterTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/HideInShadowsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/PickPocketTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/TrapDisarmTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Objects/TrapSearchTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/SwimmingGauntletsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EncumbranceBandTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/MonsterHitDiceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/MimicStatBlockTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/MimicSpiderShopkeeperAbilityTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/SpiderAmbushTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/WebSpinnerSanctuaryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/StatBoostEquipmentTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CloakOfProtectionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CreatureEquipmentUseTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CreatureDeathTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/CauseOfDeathTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/KillCreditTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Actor/EquipmentUseTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Combat/SanctuarySaveTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SanctuarySpellTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellcastingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/MonsterSpellcastingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EditorFieldTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RecordEditorTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ScriptedInputTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ActionPaidOnceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/TileUnderMouseTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/WalkEndTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DoorForcingTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/OpenLocksTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/NewRunStateTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/DexterityTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/AbilityTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellDataLoadTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellRegistryTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellEffectTableTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/KnockSpellTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SilenceSpellTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/NoEffectSpellTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ItemTileStartupTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/RendererSizeTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EditorLayoutTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SafeFileTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/EditorSaveTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/InventoryPersistenceTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/HungerSystemTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/LoadRefusalTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SaveRequiredKeysTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SaveFieldNamesTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ColorPairTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellProgressionTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/CureLightWoundsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/ConstitutionShareOfHitPointsTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Systems/SpellFailureTest.cpp
)

message(STATUS "Found ${CMAKE_CURRENT_LIST_LENGTH} test source files: ${TEST_SOURCES}")

# Explicitly list parent project sources (excludes main.cpp)
set(PARENT_SOURCE_DIR "${CMAKE_SOURCE_DIR}/src")
set(PARENT_SOURCES
    # Game
    ${PARENT_SOURCE_DIR}/Game.cpp

    # Renderer (raylib)
    ${PARENT_SOURCE_DIR}/Renderer.cpp
    ${PARENT_SOURCE_DIR}/FighterSheet.cpp
    ${PARENT_SOURCE_DIR}/FighterSheet.h
    ${PARENT_SOURCE_DIR}/FighterSprite.cpp
    ${PARENT_SOURCE_DIR}/AdventurerLayer.cpp
    ${PARENT_SOURCE_DIR}/AdventurerLayer.h
    ${PARENT_SOURCE_DIR}/BestiarySheet.cpp
    ${PARENT_SOURCE_DIR}/BestiarySheet.h
    ${PARENT_SOURCE_DIR}/DungeonSheet.cpp
    ${PARENT_SOURCE_DIR}/DungeonSheet.h
    ${PARENT_SOURCE_DIR}/Facing.cpp
    ${PARENT_SOURCE_DIR}/Facing.h
    ${PARENT_SOURCE_DIR}/PlayerMotion.cpp
    ${PARENT_SOURCE_DIR}/PlayerMotion.h
    ${PARENT_SOURCE_DIR}/InputSystem.cpp

    # Actor
    ${PARENT_SOURCE_DIR}/Actor.cpp
    ${PARENT_SOURCE_DIR}/AbilityAllocation.cpp
    ${PARENT_SOURCE_DIR}/Lifespan.cpp
    ${PARENT_SOURCE_DIR}/ThiefSkills.cpp
    ${PARENT_SOURCE_DIR}/MenuThiefSkills.cpp
    ${PARENT_SOURCE_DIR}/Encumbrance.cpp
    ${PARENT_SOURCE_DIR}/Attacker.cpp
    ${PARENT_SOURCE_DIR}/AttackStrength.cpp
    ${PARENT_SOURCE_DIR}/MonsterAttacker.cpp
    ${PARENT_SOURCE_DIR}/PlayerAttacker.cpp
    ${PARENT_SOURCE_DIR}/Pickable.cpp
    ${PARENT_SOURCE_DIR}/InventoryOperations.cpp
    ${PARENT_SOURCE_DIR}/Stairs.cpp
    ${PARENT_SOURCE_DIR}/Creature.cpp
    ${PARENT_SOURCE_DIR}/Item.cpp


    # Ai
    ${PARENT_SOURCE_DIR}/Ai.cpp
    ${PARENT_SOURCE_DIR}/AiMonster.cpp
    ${PARENT_SOURCE_DIR}/AiMonsterConfused.cpp
    ${PARENT_SOURCE_DIR}/PlayerController.cpp
    ${PARENT_SOURCE_DIR}/PlayerTurn.cpp
    ${PARENT_SOURCE_DIR}/PickPocket.cpp
    ${PARENT_SOURCE_DIR}/AiShopkeeper.cpp
    ${PARENT_SOURCE_DIR}/AiMimic.cpp
    ${PARENT_SOURCE_DIR}/AiMonsterRanged.cpp
    ${PARENT_SOURCE_DIR}/AiSpider.cpp
    ${PARENT_SOURCE_DIR}/AiWebSpinner.cpp

    # Menu
    ${PARENT_SOURCE_DIR}/AnimationBarrierMenu.cpp
    ${PARENT_SOURCE_DIR}/BaseMenu.cpp
    ${PARENT_SOURCE_DIR}/ListMenu.cpp
    ${PARENT_SOURCE_DIR}/NotificationMenu.cpp
    ${PARENT_SOURCE_DIR}/Menu.cpp
    ${PARENT_SOURCE_DIR}/MenuClass.cpp
    ${PARENT_SOURCE_DIR}/MenuAbilityScores.cpp
    ${PARENT_SOURCE_DIR}/MenuGender.cpp
    ${PARENT_SOURCE_DIR}/MenuName.cpp
    ${PARENT_SOURCE_DIR}/MenuRace.cpp
    ${PARENT_SOURCE_DIR}/MenuBuy.cpp
    ${PARENT_SOURCE_DIR}/MenuSell.cpp
    ${PARENT_SOURCE_DIR}/MenuTrade.cpp
    ${PARENT_SOURCE_DIR}/MenuSpellCast.cpp
    ${PARENT_SOURCE_DIR}/ContextMenu.cpp
    ${PARENT_SOURCE_DIR}/DeathMenu.cpp

    # ActorTypes
    ${PARENT_SOURCE_DIR}/MonsterAbilityTables.cpp
    ${PARENT_SOURCE_DIR}/Player.cpp

    # Gui
    ${PARENT_SOURCE_DIR}/Gui.cpp

    # Map
    ${PARENT_SOURCE_DIR}/Map.cpp
    ${PARENT_SOURCE_DIR}/TreasureRoom.cpp
    ${PARENT_SOURCE_DIR}/DungeonGenerator.cpp
    ${PARENT_SOURCE_DIR}/DungeonNames.cpp
    ${PARENT_SOURCE_DIR}/FovMap.cpp
    ${PARENT_SOURCE_DIR}/Minimap.cpp
    ${PARENT_SOURCE_DIR}/TileUnderMouse.cpp
    ${PARENT_SOURCE_DIR}/CostOverlay.cpp

    # Items
    ${PARENT_SOURCE_DIR}/ItemClassification.cpp
    ${PARENT_SOURCE_DIR}/MagicalItemEffects.cpp

    # Systems
    ${PARENT_SOURCE_DIR}/TargetingMenu.cpp
    ${PARENT_SOURCE_DIR}/TargetingSystem.cpp
    ${PARENT_SOURCE_DIR}/SpellAnimations.cpp
    ${PARENT_SOURCE_DIR}/EncounterPlanner.cpp
    ${PARENT_SOURCE_DIR}/SpawnUtils.cpp
    ${PARENT_SOURCE_DIR}/HungerSystem.cpp
    ${PARENT_SOURCE_DIR}/BuffSystem.cpp
    ${PARENT_SOURCE_DIR}/LevelUpSystem.cpp
    ${PARENT_SOURCE_DIR}/MessageSystem.cpp
    ${PARENT_SOURCE_DIR}/RenderingManager.cpp
    ${PARENT_SOURCE_DIR}/InputHandler.cpp
    ${PARENT_SOURCE_DIR}/GameStateManager.cpp
    ${PARENT_SOURCE_DIR}/LevelManager.cpp
    ${PARENT_SOURCE_DIR}/CreatureManager.cpp
    ${PARENT_SOURCE_DIR}/MenuManager.cpp
    ${PARENT_SOURCE_DIR}/DisplayManager.cpp
    ${PARENT_SOURCE_DIR}/GameLoopCoordinator.cpp
    ${PARENT_SOURCE_DIR}/AnimationSystem.cpp
    ${PARENT_SOURCE_DIR}/ProjectileLaunch.h
    ${PARENT_SOURCE_DIR}/ContentRegistry.cpp
    ${PARENT_SOURCE_DIR}/ContentRegistryIO.cpp
    ${PARENT_SOURCE_DIR}/BodyPlanRegistry.cpp
    ${PARENT_SOURCE_DIR}/TileConfig.cpp
    ${PARENT_SOURCE_DIR}/StartupSteps.cpp
    ${PARENT_SOURCE_DIR}/TileRefJson.cpp
    ${PARENT_SOURCE_DIR}/FloatingTextSystem.cpp
    ${PARENT_SOURCE_DIR}/BalanceViewer.cpp
    ${PARENT_SOURCE_DIR}/ContentEditor.cpp
    ${PARENT_SOURCE_DIR}/DecorEditor.cpp
    ${PARENT_SOURCE_DIR}/EditorField.cpp
    ${PARENT_SOURCE_DIR}/EditorInput.cpp
    ${PARENT_SOURCE_DIR}/ItemEditor.cpp
    ${PARENT_SOURCE_DIR}/ListCursor.cpp
    ${PARENT_SOURCE_DIR}/MonsterEditor.cpp
    ${PARENT_SOURCE_DIR}/Palette.cpp
    ${PARENT_SOURCE_DIR}/PrefabLibrary.cpp
    ${PARENT_SOURCE_DIR}/RecordEditor.cpp
    ${PARENT_SOURCE_DIR}/RoomEditor.cpp
    ${PARENT_SOURCE_DIR}/SpellEditor.cpp
    ${PARENT_SOURCE_DIR}/ContentSave.cpp
    ${PARENT_SOURCE_DIR}/SafeFile.cpp
    ${PARENT_SOURCE_DIR}/DataFileText.cpp
    ${PARENT_SOURCE_DIR}/DataManager.cpp
    ${PARENT_SOURCE_DIR}/ShopKeeper.cpp
    ${PARENT_SOURCE_DIR}/ShopkeeperFactory.cpp
    ${PARENT_SOURCE_DIR}/ItemEnhancements.cpp
    ${PARENT_SOURCE_DIR}/SpellRegistry.cpp
    ${PARENT_SOURCE_DIR}/SpellSystem.cpp
    ${PARENT_SOURCE_DIR}/Spellcasting.cpp

    # Factories
    ${PARENT_SOURCE_DIR}/MonsterFactory.cpp
    ${PARENT_SOURCE_DIR}/TurnUndead.cpp
    ${PARENT_SOURCE_DIR}/Vision.cpp
    ${PARENT_SOURCE_DIR}/Pickup.cpp
    ${PARENT_SOURCE_DIR}/MonsterCreator.cpp
    ${PARENT_SOURCE_DIR}/MonsterSpellcasting.cpp
    ${PARENT_SOURCE_DIR}/MonsterPoison.cpp
    ${PARENT_SOURCE_DIR}/MonsterStrike.cpp
    ${PARENT_SOURCE_DIR}/MonsterRegistry.cpp
    ${PARENT_SOURCE_DIR}/ItemFactory.cpp
    ${PARENT_SOURCE_DIR}/ItemCreator.cpp
    ${PARENT_SOURCE_DIR}/ItemRegistry.cpp

    # Objects
    ${PARENT_SOURCE_DIR}/Web.cpp
    ${PARENT_SOURCE_DIR}/Wording.cpp
    ${PARENT_SOURCE_DIR}/Trap.cpp

    # Utils
    ${PARENT_SOURCE_DIR}/Dijkstra.cpp
    ${PARENT_SOURCE_DIR}/Pathfinding.cpp
    ${PARENT_SOURCE_DIR}/UniqueId.cpp

    # Combat
    ${PARENT_SOURCE_DIR}/GameContext.cpp
    ${PARENT_SOURCE_DIR}/WeaponDamageRegistry.cpp
    ${PARENT_SOURCE_DIR}/ArmorClass.cpp
    ${PARENT_SOURCE_DIR}/DamageResolver.cpp
    ${PARENT_SOURCE_DIR}/SavingThrow.cpp
    ${PARENT_SOURCE_DIR}/ConstitutionTracker.cpp
    ${PARENT_SOURCE_DIR}/HealthPool.cpp
    ${PARENT_SOURCE_DIR}/ExperienceReward.cpp

    # UI
    ${PARENT_SOURCE_DIR}/KeyHints.cpp
    ${PARENT_SOURCE_DIR}/PanelDrawing.cpp
    ${PARENT_SOURCE_DIR}/InventoryUI.cpp
    ${PARENT_SOURCE_DIR}/ItemRow.cpp
    ${PARENT_SOURCE_DIR}/ControlsMenu.cpp
    ${PARENT_SOURCE_DIR}/LevelUpUI.cpp
    ${PARENT_SOURCE_DIR}/CharacterSheetUI.cpp
)

message(STATUS "Found ${CMAKE_CURRENT_LIST_LENGTH} parent source files")

# Create test executable with both test sources and parent sources
add_executable(test_exe ${TEST_SOURCES} ${PARENT_SOURCES})

# Add TESTING_MODE definition for test-specific code
target_compile_definitions(test_exe PRIVATE TESTING_MODE)

# An enumerator no switch handles is a compile error, so a value added to an enum
# cannot fall through to whatever follows the switch, and so is a discarded [[nodiscard]]
# result. The same flags as the game target in CMakeLists.txt, so the two builds refuse
# the same code.
if(MSVC)
    target_compile_options(test_exe PRIVATE /we4062 /we4834)
else()
    target_compile_options(test_exe PRIVATE -Werror=switch -Werror=unused-result)
endif()

# Link against Google Test and required libraries
target_link_libraries(test_exe
    PRIVATE
        GTest::gtest
        raylib
        nlohmann_json::nlohmann_json
)

# For MSVC, add compile options
if(MSVC)
    target_compile_options(test_exe PRIVATE /W3 /utf-8)
    set_target_properties(test_exe PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:test_exe>")
    # A non-incremental link keeps the PDB from growing on every link.
    target_link_options(test_exe PRIVATE $<$<CONFIG:Debug>:/INCREMENTAL:NO>)
endif()

# Copy tileset BMPs to test build directory (optional - enables tile rendering)
if(EXISTS "${CMAKE_SOURCE_DIR}/tileset.bmp")
    add_custom_command(TARGET test_exe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/tileset.bmp"
            $<TARGET_FILE_DIR:test_exe>/tileset.bmp)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/tileset1.bmp")
    add_custom_command(TARGET test_exe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/tileset1.bmp"
            $<TARGET_FILE_DIR:test_exe>/tileset1.bmp)
endif()

# Add custom target to run tests
add_custom_target(test_run
    COMMAND test_exe
    DEPENDS test_exe
    WORKING_DIRECTORY $<TARGET_FILE_DIR:test_exe>
    COMMENT "Running unit tests"
)

# Enable CTest and add test with proper working directory
include(CTest)
enable_testing()
add_test(NAME unit_tests COMMAND test_exe)
set_tests_properties(unit_tests PROPERTIES WORKING_DIRECTORY $<TARGET_FILE_DIR:test_exe>)
