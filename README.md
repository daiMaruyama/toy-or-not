<img width="460" height="215" alt="header" src="https://github.com/user-attachments/assets/91934bbc-8e9c-4e0b-b068-5bcc8d4e28eb" />

# Toy or Not ?

人間とおもちゃに分かれて遊ぶ、最大8人のオンライン対戦かくれんぼです。

Steamで2027年2月発売予定：https://store.steampowered.com/app/5582500/

開発名はToonStoryです。プロジェクトファイルとC++のモジュールは、今もこの名前を使っています。

https://github.com/user-attachments/assets/cc3d75a0-89a7-4c05-a74d-c5f1be18c925

## プロジェクト情報

| 項目 | 内容 |
|---|---|
| ジャンル | 非対称対戦アクション（PvP） |
| エンジン・言語 | Unreal Engine 5.8 / C++ |
| 対象プラットフォーム | Windows（Steam） |
| 開発環境 | Windows（Visual Studio 2022）/ macOS（Xcode） |
| 開発期間 | 2026年9月〜 開発中 |
| 制作人数 | 3名 |

## ゲームの概要

**おもちゃ側**

- 人間の視界に入っていても、凝視されていなければ動けます。凝視されると遅くなり、すぐに止まります。止まったら、どの人間からも見えなくなるまで動けません。
- 部屋に散らばった電池を集めます。必要な数がそろうと、ラジコンの車で出口へ逃げられます。
- 捕まって箱に入れられた仲間を、外から救助します。

**人間側**

- 怪しいおもちゃを凝視して止め、捕まえて、おもちゃ箱に入れます。
- 制限時間までおもちゃを逃がさないか、全員を箱に入れれば勝ちです。

**1試合の流れ**

ロビーでステージと人数を決める → ステージに入って試合開始 → おもちゃが車で脱出すればおもちゃの勝ち、時間切れか全員を箱に入れれば人間の勝ち → 結果を見てロビーに戻る

## システム構成

- **サーバー権威**：部屋を作った人のPCがサーバーを兼ねるリッスンサーバーです。凝視で止める、捕まえる、箱に入れる、勝ち負けは、サーバー側（`ATBGameMode`、`ATBBox`など）で判定します。クライアントは入力を送り、結果を受け取って表示します。
- **入力の送信**：移動と凝視のボタンは、CharacterMovementの移動データに乗せて送ります。捕まえる・置く・挑発などの操作は、サーバーRPCで送ります。
- **ゲーム状態の管理と同期**：試合の段階・残り時間・集めた電池の数は`ATBGameState`に、各プレイヤーの陣営・準備・止まっているか・凝視のされ方は`ATBPlayerState`に置き、レプリケーションで全員に配ります。
- **セッション管理**：`UTBSession`がOnline Subsystemを使います。既定はLAN（Null）です。同じ実行ファイルを `-SteamMode` または `-LANMode` で起動すると、再ビルドせずに[通信方式を選べます](docs/PLAYTEST.md#通信方式の切り替え)。
- **ボイスチャット**：UE標準のVOIPで音声を送受信し、距離による音量と、箱越しにこもる聞こえ方を`UTBVoiceComponent`で付けます。
- **UI**：画面の配置と見た目はWidget Blueprint（WBP、Content側）で作り、表示する内容（文言・数値・表示の切り替え）はC++の親クラスが決めます。
- **パラメータ管理**：ルール・キャラ・演出の値はData Asset（`UTBRuleData`、`UTBCharacterData`、`UTBConfigData`）に置き、どのアセットを使うかはプロジェクト設定（`UTBDataSettings`）で選びます。
- **モジュール**：ゲーム本体の`ToonStory`（Runtime）と、エディタ専用の`ToonStoryEditor`（Editor）に分けています。MCPサーバーを操作するエディタ拡張は[Plugins/MaruyamaEditorExtension](Plugins/MaruyamaEditorExtension)にあります。

## 主な仕組みとコードの入口

| 機能 | 入口 | 詳しい説明 |
|---|---|---|
| 部屋の作成・検索・参加 | [TBSession](Source/ToonStory/Core/TBSession.cpp) | [タイトルと画面遷移](docs/TITLE_FLOW.md) |
| 試合の進行、陣営の割り振り、勝ち負け | [TBGameMode](Source/ToonStory/Core/TBGameMode.cpp) | [試遊手順](docs/PLAYTEST.md) |
| 凝視でおもちゃが止まる判定 | [TBRuleMath](Source/ToonStory/GamePlay/TBRuleMath.h)（計算）、[TBGameMode](Source/ToonStory/Core/TBGameMode.cpp)の`EvaluateGaze`（毎フレームの判定） | |
| 捕まえる・運ぶ・箱に入れる・救助 | [TBCharacter](Source/ToonStory/Character/TBCharacter.cpp)（捕まえて運ぶ）、[TBBox](Source/ToonStory/GamePlay/TBBox.cpp)（箱に入れる・救助） | |
| 車での脱出 | [TBEscapeVehicle](Source/ToonStory/GamePlay/Items/TBEscapeVehicle.cpp) | [脱出車両と出口](docs/ESCAPE_VEHICLE.md) |
| 近くの人の声だけが聞こえるボイスチャット | [TBVoiceComponent](Source/ToonStory/Character/TBVoiceComponent.cpp) | 関連：[トランシーバー](docs/WALKIE_TALKIE.md) |
| ゲームルール・キャラクターのパラメータ | [TBRuleData](Source/ToonStory/Data/TBRuleData.h)（値はData Assetの`DA_TBRules`） | |
| NPC | [TBNPCController](Source/ToonStory/Character/TBNPCController.cpp) | [NPC](docs/NPC.md) |
| パフォーマンス計測（コンソールの`TBBench`） | [TBBenchmark](Source/ToonStory/Dev/TBBenchmark.cpp) | |

## ビルドと実行

Unreal Engine 5.8を使います。

### clone

`Content/`（マップ、モデル、WBP、音声など）は、別の非公開リポジトリをサブモジュールとして入れています。アクセス権がない場合、C++のコードは読めますが、アセットがないのでエディタでは遊べません。

ソースコードを読むだけなら：

    git clone https://github.com/daiMaruyama/toy-or-not.git

開発メンバー（アセットも取得する）：

    git clone --recurse-submodules https://github.com/daiMaruyama/toy-or-not.git

### Windows（Visual Studio 2022）

1. `ToonStory.uproject`を右クリックし、Generate Visual Studio project filesを選びます。
2. 生成された`.sln`を開き、Development Editor / Win64でビルドします。
3. `ToonStory.uproject`を開いてエディタを起動します。

### macOS（Xcode）

`ToonStory.uproject`を開きます。初回起動時にモジュールのビルドを求められたらYesを選びます。

必要なツール、OSごとの設定、ビルドに失敗したときの対処は[開発環境セットアップ](docs/GIT_SETUP.md)を見てください。

### 遊ぶ・試す

- 1台でも、ロビーの設定でNPCを足せば試合ができます：[NPC](docs/NPC.md)
- LANやSteamで別のPCとつなぐ：[試遊手順](docs/PLAYTEST.md)
- Windows版のパッケージを作る：[Scripts/PackageWindows.ps1](Scripts/PackageWindows.ps1)
- ステージを編集する：[UEエディタでのステージ編集](docs/STAGE_EDITING.md)

## 開発の進め方

GitHubのPull Requestを中心に進めています。PRを出す前に、変更した本人が中身を説明できるかをクイズで確かめます。クイズはレビューとテストの代わりではなく、そのあとCodeRabbitのレビューとCIを通してからマージします。

1. `feature/日付_内容`（例：`feature/20261209_Benchmark`）のブランチで作業し、コミットする
2. `/quiz`（Codexは`$quiz`）で、変更の内容を問う3問に答えて合格する
3. pushして、[PRテンプレート](.github/pull_request_template.md)に沿ってPRを作る。本文に合格の行を貼る
4. CodeRabbitのレビューとCIのクイズの確認を通す
5. マージする

クイズに合格していないコミットをpushさせないフックがあります。cloneしたら最初に1回、有効にしてください。

    git config core.hooksPath .agents/githooks

**テスト**

- ルールの計算（凝視・救助・勝ち負けなど）：[Tests/RuleTests.cpp](Tests/RuleTests.cpp)。UEを使わずにコンパイルして動かせます。Macでの例：

      clang++ -std=c++20 Tests/RuleTests.cpp -o RuleTests && ./RuleTests

- ゲーム内の挙動：UEの自動テストで確かめます。項目ごとの手順は[受入テスト](docs/ACCEPTANCE_TESTS.md)と各ドキュメントにあります。

**AIエージェント**

CodexとClaude Codeを使っています。作業の取り決めは[AIエージェント向けの作業ルール](AGENTS.md)にあります。

## フォルダ構成

    .
    ├── Source/
    │   ├── ToonStory/          ゲーム本体のC++コード
    │   │   ├── Core/           部屋の作成・参加、ロビー、試合進行
    │   │   ├── Character/      プレイヤーとNPCの移動・動作・見た目
    │   │   ├── GamePlay/       捕獲・救助・収集、ステージの仕掛け
    │   │   ├── UI/             メニュー、HUD、ロード画面を動かすC++コード
    │   │   ├── Audio/          BGM・効果音の再生と制御
    │   │   ├── Input/          キーの割り当て変更と操作キーの表示
    │   │   ├── Data/           ゲームルールやキャラクター設定の型定義
    │   │   ├── Dev/            計測などの開発用コマンド
    │   │   └── Tests/          ロビー・試合進行・UIなどのUE自動テスト
    │   └── ToonStoryEditor/    エディタ専用のC++ツール
    ├── Content/                WBP、マップ、モデル、音声など（Gitサブモジュール）
    ├── Config/                 エンジンとゲームの設定
    ├── Plugins/                エディタ拡張プラグイン
    ├── Scripts/                ビルド・パッケージ作成などのスクリプト
    ├── Tests/                  ゲームルールのテスト（RuleTests.cpp）
    └── docs/                   開発・試遊・検証の手順

## ドキュメント

ステージの仕掛けごとの説明は[docs/](docs/)にあります（鏡、部屋の照明、ママの到着、囮のおもちゃ、押せる小物など）。
