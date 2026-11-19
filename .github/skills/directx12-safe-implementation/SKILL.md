---
name: directx12-safe-implementation
description: "閃斬のC++/DirectX12実装で、既存の文字コード、コンストラクタ規約、MSVCプロジェクト登録、GPUリソース・Descriptor・Upload領域の寿命を確認して変更する。描画変更、新規cpp/h追加、GPUリソース更新・解放の修正で使う。調査だけ、UI仕様の抽出だけ、汎用設計の相談には使わない。"
---

# DirectX12を含むC++変更の実装手順

## 入力・出力
入力は実装する機能と受け入れ条件。処理経路が未確定なら
[調査スキル](../senzan-investigation/SKILL.md)の必要な部分だけ先に行う。
出力は変更差分、登録状況、該当する寿命表、検証への引き継ぎ事項。
このスキルが書かれていること自体は、正しさや検証完了の証拠ではない。

## 1. 変更対象を確定
開始時の差分を記録し、今回触るファイルと元から変更されているファイルを分ける。
対象の近傍実装から、初期化リスト、命名、所有権、エラー処理の実際の規約を抽出する。
一般的な好みで既存スタイルへ一括変更をかけない。

BOM・改行は[プローブ](../senzan-investigation/scripts/repo_probe.py)で対象を読む。

```powershell
py -3 .github/skills/senzan-investigation/scripts/repo_probe.py --root .
```

プローブのHEAD比較とは別に、作業開始時点の状態を記録する。
BOMなしを即座に異常としない。既存ファイルの文字コード・BOM・改行を保持し、
新規ファイルの形式はプロジェクト規約または近傍ファイルを根拠に決める。
判断できない形式を、推測でUTF-8へ変換しない。

## 2. GPU変更がある場合の必須設計
[寿命表](../senzan-investigation/references/report-templates.md#gpu-lifetime)を埋める。
対象はResourceだけでなく、参照されるDescriptorスロット、Upload領域、
Command Allocatorなど、今回変更する再利用可能領域を含む。

実コードから、生成者、CPU所有者、最後の使用、使用キュー、
完了を表すFenceと値、解放・再利用条件を特定する。
複数キューの場合は、それぞれの使用と依存関係を追い、別Fenceの値を単純比較しない。

- GPUが使用中の領域を上書き・再利用・解放しない。
- CPU側のポインタ破棄、ComPtrのスコープ終了だけをGPU完了の証拠にしない。
- Resource Barrierの状態遷移を、CPUからの解放許可と同一視しない。
- 問題回避だけを目的に毎フレームの全GPU待機を追加しない。
- 完了条件が不明なら、危険な寿命変更を止め、必要な追跡箇所を示す。

既存の遅延解放・フレーム別領域・Fence管理をまず再利用する。
新しい管理機構は必要性と既存機構で足りない理由がある場合に限る。
詳細の確認先は[公式資料](../senzan-investigation/references/official-sources.md)。

## 3. 新規C++ファイルの登録
実際のビルド正本を確認する。
手管理の `.vcxproj` なら、対応する `ClCompile` / `ClInclude` と
既存 `.vcxproj.filters` の配置規約を確認して登録する。
構成別Condition、ExcludedFromBuild、PCH設定、関連するprops/targetsも確認する。

生成された `.vcxproj` なら、直接編集せず生成元の設定へ反映する。
`.filters` はIDE表示の分類であり、コンパイル参加の独立した証拠ではない。
ワイルドカードやImportで判定できないものを「登録漏れ」と断定しない。

## 4. 実装・引き継ぎ
依頼を満たす最小差分を作り、BOM・改行・登録差分を作業前後で比較する。
GPUに無関係な変更へGPU表を強制しない。逆に「UIだからGPUは無関係」と決めつけない。

[senzan-verification](../senzan-verification/SKILL.md)へ、変更ファイル、
検証対象、期待結果、起動・入力条件を渡す。
C++変更はDebug x64、共有ヘッダー変更はRelease x64も確認するという
ユーザー提示方針を適用する。構成の実在と実コマンドはローカルで確認する。
存在しない構成や利用できない環境は、成功扱いせず未検証とする。
