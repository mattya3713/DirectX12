# 根拠と適用範囲

## ユーザーから提示された要件
このパッケージは、会話で提示された以下の案を土台にしている。
- 閃斬の調査、DirectX12実装安全性、検証、UI資料実装、ゲームプレイ追跡、コミット準備の6分野。
- Graphify / rg / repo_map / DESIGN.mdを用いた調査。
- 「入口 → 状態変化 → 所有者 → 破棄地点」の出力。
- BOM、cpp/hのプロジェクト登録、初期化リスト、GPU寿命、Debug x64、
  共有ヘッダー変更時のRelease x64。
- CPUテスト、ビルド、実機、見た目の証拠を分離すること。

これらは「ユーザー案にある要件・探索候補」であり、現リポジトリの内容を読んで
確認した事実ではない。元の4スキルの実ファイルも、この作成時点では確認していない。

## 今回追加した設計
発動条件・対象外条件、入出力契約、失敗時の分岐、読み取り専用プローブ、
検証表、UI仕様IDの対応、ゲームプレイ時系列、手動起動のコミット準備は
今回作成した手順設計であり、既存プロジェクト規約からの引用ではない。

## 公式資料（作成時に確認）
### VS Code Agent Skills
`https://code.visualstudio.com/docs/agent-customization/agent-skills`

SKILL.md、name/description、Copilot用の.github/skills、
手動の/skill-name、disable-model-invocation、読み込み確認の手順。

### GitHub：Agent Skillsの追加
`https://docs.github.com/en/copilot/how-tos/copilot-on-github/customize-copilot/customize-cloud-agent/add-skills`

スキルは指示・スクリプト・資料をまとめられる。
このパッケージでは端末操作の一括事前承認を設定していない。

### GitHub：カスタマイズの区別
`https://docs.github.com/en/copilot/reference/customization-cheat-sheet`

常時の指示、タスクごとのスキル、決められた時点の処理を担うHooksなどの役割。
このパッケージはHookやCIを自動設定しない。

### Microsoft：Fence-Based Resource Management
`https://learn.microsoft.com/en-us/windows/win32/direct3d12/fence-based-resource-management`

Fenceによる領域の使用完了確認と再利用。

### Microsoft：Direct3D 11から12への移行
`https://learn.microsoft.com/en-us/windows/win32/direct3d12/porting-from-direct3d-11-to-direct3d-12`

アプリケーションによるリソース寿命の管理と、GPU処理の完了確認。

### Microsoft：vcxproj.filters
`https://learn.microsoft.com/en-us/cpp/build/reference/vcxproj-filters-files?view=msvc-170`

.filtersはSolution Explorerでの論理グループを扱う。
そのため「.filtersにある」だけでは、対象構成でのコンパイルを証明しない。

## 未確認事項
閃斬の実ファイル、ビルド/検査スクリプトの引数、Graphifyの起動方法、
Windows上でのプローブ実行、Copilotによるスキル選択、
Debug/Releaseビルド、ゲーム起動、GPU・UI・ゲームプレイ動作。
