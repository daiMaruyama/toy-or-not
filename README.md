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

Source/
  ToonStory/
    Core/           部屋の作成・検索・参加、ロビー、試合進行、プレイヤー状態
    Character/      キャラクターの移動・動作・見た目
    GamePlay/       捕獲・救助・アイテム収集、ステージの仕掛け
    UI/             タイトル、ロビー、設定、チャット、HUD、ロード画面のC++実装
    Audio/          効果音・BGMなどの音声処理
    Input/          入力関連の処理
    Data/           ゲームルールやキャラクターなどの設定・データ型
    Tests/          ロビー、試合進行、キャラクター、UIなどの自動テスト
  ToonStoryEditor/  エディタ用C++モジュール
Config/             エンジンとプロジェクトの設定
Content/            マップ、Widget Blueprint、モデル、音声などのアセット
Plugins/            エディタ拡張
docs/               開発・試遊・検証のドキュメント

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
