# Current Task — Profiler表示を一定間隔で更新するよう変更(読めない問題の修正)

## Goal

`Profiler::DrawImGui()`が毎フレームの生の計測値をそのまま表示しており、
FPS/CPU/GPUいずれも数値が常時チラついて読めない状態になっている。
表示だけを一定間隔(0.5秒に1回程度)でスナップショット更新するように変更し、
実際の計測(内部の記録処理)は毎フレームのまま変えない。

## Why Now

ユーザー直接指摘:「Plofilerが常に動いていて意味をなしてない/値が見れない」。

## 前提知識(着手前に読むこと)

- `SourceCode/99_Utility/Profiling/Profiler.h/.cpp`: `m_CpuMilliseconds`
  (`BeginFrame()`で毎フレームクリアされ`RecordCpuMilliseconds()`で書き込まれる)。
  `DrawImGui()`がFPS(`GameTime::GetDeltaTime()`から毎フレーム再計算)・CPU
  (`m_CpuMilliseconds`をそのまま列挙)・GPU(`DirectX12::ReadGpuMilliseconds()`を
  毎フレーム呼んでその場の値を表示)を、一切の平滑化・間引きなしにその場で
  表示している箇所(89〜124行目)。
- `GameTime::GetDeltaTime()`: 既存のフレーム時間取得API(他の場所でも使われている
  既存の仕組みをそのまま使うこと)。

## Required Behavior

1. `Profiler`クラスに表示用のスナップショット状態を追加する:
   - `float m_DisplayRefreshTimer = 0.0f;`(経過時間の積算用)
   - `float m_DisplayFps = 0.0f;`
   - `float m_DisplayDeltaMs = 0.0f;`
   - `std::map<std::string, float> m_DisplayCpuMilliseconds;`
   - `std::map<std::string, float> m_DisplayGpuMilliseconds;`
   - 更新間隔は`constexpr float kDisplayRefreshInterval = 0.5f;`のような定数として
     ファイル内にまとめる(マジックナンバーを埋め込まない)。
2. `DrawImGui()`の先頭付近で、`m_DisplayRefreshTimer += GameTime::GetDeltaTime();`し、
   `kDisplayRefreshInterval`以上経過していたら:
   - `m_DisplayRefreshTimer = 0.0f;`(またはあふれた分を引く形でもよい)。
   - その時点の生の値(FPS/デルタタイム・`m_CpuMilliseconds`の中身・
     `GpuScopes()`+`ReadGpuMilliseconds()`から求まるGPU計測値)を、上記の
     `m_Display*`メンバへコピーする。
3. 実際の画面表示(`ImGui::Text(...)`で出している箇所)は、生の値ではなく
   `m_Display*`メンバの値を使うように変更する(表示だけがスナップショット
   経由になる。計測自体=`RecordCpuMilliseconds()`/`GpuBegin()`/`GpuEnd()`の
   呼び出し元・頻度は一切変更しないこと)。
4. GPU計測(`GpuScopes()`のループ)は、スナップショット更新のタイミングでのみ
   `ReadGpuMilliseconds()`を呼び、その結果を`m_DisplayGpuMilliseconds`
   (ラベル→ms、または「計測中」を表す何らかの状態)へ格納する。それ以外の
   フレームでは`m_DisplayGpuMilliseconds`をそのまま表示するだけにする。

## Non Goals

- 移動平均・グラフ表示等の高度な平滑化(単純なスナップショット間引きのみでよい)。
- 更新間隔をユーザーが変更できるUIの追加。
- `Profiler`の計測ロジック自体(`ScopedTimer`・GPUタイムスタンプの仕組み)の変更。

## Acceptance Criteria

- Profilerパネルの数値(FPS・CPU各項目・GPU各項目)が、0.5秒に1回程度の
  頻度でしか更新されず、目で読める速度になる。
- 表示が更新されていない間も、内部の計測(次の更新時に使われる値)は
  毎フレーム継続して行われている(表示を止めても実際の計測が止まらないこと)。
- 既存の計測結果の正しさ(値そのものの意味)は変わらない。
- Debug|x64ビルド 0警告0エラー。

## Priority

HIGH(ユーザー直接指摘。デバッグ作業に支障が出ている)

## Scope

- `SourceCode/99_Utility/Profiling/Profiler.h/.cpp`のみ。
- 他ファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
