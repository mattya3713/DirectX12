# 関数コメント形式の再確認

本人指定により、関数Doxygenを枠付き・入出力方向付きの形式へ揃える。
コミット済みソースを再検索した結果、方向指定のない旧形式の `@param` は `PMXActor.h` の5行に残る。本人の方針に沿い、旧PMXの書式だけを変える作業は見送った。
この検索は旧形式の `@param` が残る場所を調べるもので、枠の幅や説明の内容は個別のレビュー記録を参照する。

初回調査で挙がったファイル。
- `DirectX12/SourceCode/00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossLaser.h`
- `DirectX12/SourceCode/00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossRootMotion.h`
- `DirectX12/SourceCode/00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossShout.h`
- `DirectX12/SourceCode/00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossSpin.h`
- `DirectX12/SourceCode/00_Game/10_Object/10_MeshObject/00_Character/Character.h`
- `DirectX12/SourceCode/00_Game/10_Object/10_MeshObject/MeshObject.h`
- `DirectX12/SourceCode/00_Game/10_Object/30_UIObject/UILayoutModel.h`
- `DirectX12/SourceCode/00_Game/20_UI/UILayoutRuntime.h`
- `DirectX12/SourceCode/00_Game/30_Camera/60_LockOn/LockOnCamera.h`
- `DirectX12/SourceCode/00_Game/60_Combat/CombatCoordinator.h`
- `DirectX12/SourceCode/00_Game/60_Combat/CombatEvents.h`
- `DirectX12/SourceCode/10_Ggraphic/10_Device/DirectX/DirectX12.h`
- `DirectX12/SourceCode/10_Ggraphic/30_Asset/Parser/IMesh.h`
- `DirectX12/SourceCode/10_Ggraphic/30_Asset/Parser/IModelParser.h`
- `DirectX12/SourceCode/10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlMesh.h`
- `DirectX12/SourceCode/10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h`
- `DirectX12/SourceCode/10_Ggraphic/30_Asset/RuntimeModel/MMdl/StopSoleSelection.h`
- `DirectX12/SourceCode/10_Ggraphic/30_Asset/RuntimeModel/Mstc/MstcMesh.h`
- `DirectX12/SourceCode/10_Ggraphic/90_Legacy/PMD/PMDActor.h`
- `DirectX12/SourceCode/10_Ggraphic/90_Legacy/PMD/PMDRenderer.h`
- `DirectX12/SourceCode/10_Ggraphic/90_Legacy/PMX/PMXActor.h`
- `DirectX12/SourceCode/10_Ggraphic/90_Legacy/PMX/PMXRenderer.h`
- `DirectX12/SourceCode/99_Utility/Asset/AssetManager.h`
- `DirectX12/SourceCode/99_Utility/BehaviorTree/BTDemoEnemy.h`
- `DirectX12/SourceCode/99_Utility/BehaviorTree/BTEditorModel.cpp`
- `DirectX12/SourceCode/99_Utility/BehaviorTree/BTEditorModel.h`
- `DirectX12/SourceCode/99_Utility/BehaviorTree/CompositeNodeBase.h`
- `DirectX12/SourceCode/99_Utility/BehaviorTree/DecoratorNode.h`
- `DirectX12/SourceCode/99_Utility/BehaviorTree/RootNode.h`
- `DirectX12/SourceCode/99_Utility/Data/DataTable.h`
- `DirectX12/SourceCode/99_Utility/Localization/LocalizationTable.h`
- `DirectX12/SourceCode/99_Utility/Math/Easing/Easing.h`
- `DirectX12/SourceCode/99_Utility/Settings/SettingsManager.h`
- `DirectX12/SourceCode/99_Utility/String/FilePath/FilePath.h`
- `DirectX12/SourceCode/99_Utility/String/String.h`
