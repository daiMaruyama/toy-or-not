# Toy or Not?

『Toy or Not?』は、子ども側とおもちゃ側に分かれて遊ぶ非対称対戦アクションです。子どもはおもちゃを捕まえて箱に入れ、おもちゃは仲間を救助しながら電池を集めます。

開発名は ToonStory です。プロジェクトファイルとC++モジュールには、現在もこの名前を使っています。

## 概要

| 項目 | 内容 |
|---|---|
| ジャンル | 非対称対戦アクション（PvP） |
| エンジン・言語 | Unreal Engine 5.8 / C++ |
| 対象プラットフォーム | Windows |
| 開発環境 | Windows（Visual Studio 2022）/ macOS（Xcode） |
| 開発期間 | 2026年9月〜 開発中 |
| 制作人数 | 3名 |

## 主なフォルダ構成

.
├── Source/
│   ├── ToonStory/           ゲーム本体のC++モジュール
│   │   ├── Core/            部屋の作成・参加、ロビー、試合進行
│   │   ├── Character/       プレイヤーとNPCの移動・動作・見た目
│   │   ├── GamePlay/        捕獲・救助・収集、ステージの仕掛け
│   │   ├── UI/              メニュー、HUD、ロード画面を動かすC++コード
│   │   ├── Audio/           BGM・効果音の再生と制御
│   │   ├── Input/           キー設定・割り当て変更・操作キーの表示
│   │   ├── Data/            ルールやキャラクターの設定を定義するC++型
│   │   └── Tests/           UEの自動テスト（ロビー、試合進行、UIなど）
│   └── ToonStoryEditor/     エディタ専用のC++ツール
├── Content/                 WBP、マップ、モデル、音声など（Gitサブモジュール）
├── Config/                  エンジンとゲームの設定ファイル
├── Plugins/                 エディタ拡張プラグイン
├── Scripts/                 ビルド、Windowsパッケージ作成などのスクリプト
├── Tests/                   ゲームルールのテスト（RuleTests.cpp）
└── docs/                    セットアップ、試遊、検証の手順

## 開発環境での起動

Unreal Engine 5.8を使用します。Content/ は別リポジトリのサブモジュールなので、初回は次のコマンドでアセットも取得してください。

git clone --recurse-submodules https://github.com/daiMaruyama/toy-or-not.git

### Windows（Visual Studio 2022）

1. ToonStory.uproject を右クリックし、Generate Visual Studio project files を選びます。
2. 生成された .sln を開き、Development Editor / Win64 でビルドします。
3. ToonStory.uproject を開いてエディタを起動します。

### macOS（Xcode）

ToonStory.uproject を開きます。初回起動時にモジュールのビルドを求められたら Yes を選びます。

必要なツール、OS別の設定、ビルドに失敗した場合の対処はセットアップ手順を参照してください。

## 試遊・検証

- 試遊手順
- タイトルからロビーまでの画面遷移
- 受入テスト
- UEエディタでのステージ編集
