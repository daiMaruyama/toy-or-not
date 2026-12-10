# Steam実績

試合中の条件はホストが判定し、対象のプレイヤー本人に結果を送ります。受け取ったクライアントは、そのSteamアカウントの実績と統計だけを書き込みます。NPCを含む試合も対象です。NPCと観戦者には送りません。中止試合は勝利に加算しません。

## Steamworks側の準備

1. アプリに INT 型の `human_wins` と `toy_wins` を登録します。初期値は0、クライアントが更新できる設定にします。
2. 次のAPI名で実績を登録し、Steamworksの変更を公開します。事前検証では開発者専用セットを使います。すでに別名で登録している場合は、`Content/Data/DA_TBAchievements` を `TBAchievementData` 型で作り、統計名と実績名を実名に置き換えます。
3. DataAssetを使う場合は、Project Settingsの **Toon Story Data** にある **Steam実績** から指定します。未指定の場合は下記の名前を使います。
4. `DefaultEngine.ini` の `[OnlineSubsystemSteam]` で `SteamDevAppId` を確認し、Project Settingsの **Steam Achievements** で **Enable Steam Writes** をオンにします。既定はオフです。

勝利系は `ACH_WIN_1`、`ACH_HUMAN_WIN_1`、`ACH_TOY_WIN_1` をそれぞれ1／10／50／100回分登録します。通算は両陣営の勝利数を合算します。Steamworks側の自動解除設定は不要です。

| API名 | 条件 |
|---|---|
| `ACH_WIN_WITHOUT_FREEZE` | 一度もフリーズせず、おもちゃとして勝利 |
| `ACH_HUMAN_WIN_NO_BATTERY` | 電池を1個も回収させず、人間として勝利 |
| `ACH_ESCAPE_TOY_BOX` | おもちゃ箱から自力で脱出 |
| `ACH_MOM_ARRIVED` | ママイベントの時間切れで、両陣営の参加者全員 |
| `ACH_ESCAPE_AS_DRIVER` | 運転手として車で脱出 |
| `ACH_TOY_TAUNT` | おもちゃの煽り音が1回発動 |
| `ACH_WIN_WITH_100_TAUNTS` | 同じ試合で煽り音を100回以上発動して勝利 |
| `ACH_TOY_WIN_NO_PERSONAL_BATTERY` | 本人が電池を1個も拾わず、おもちゃとして勝利 |
| `ACH_WIN_ALL_UNLOCK_BATTERIES` | 車の解放に必要な電池をすべて本人が拾い、その試合で勝利 |
| `ACH_RESCUE_TOY` | 味方のおもちゃの救助に成功。ダミーのみの解放は対象外 |
| `ACH_LAST_TOY_RESCUE` | 他のおもちゃが全員捕まった状態で味方を救助 |
| `ACH_HUMAN_WIN_AFTER_ESCAPE_PHASE` | 車を操作できる脱出フェーズに入った後、人間として勝利 |
| `ACH_MIRROR_FREEZE` | 直接の凝視が成立していない状態で、鏡越しの凝視によっておもちゃをフリーズさせる |

## 動作確認

- テスト開始前に実績の解除状態と `human_wins`、`toy_wins` を記録します。中止試合では勝利数も勝利実績も増えないことを確認します。
- Steamのテスト用ビルドを別アカウントのホスト・ゲストで起動し、1勝で本人の陣営別、通算が各1回増えることを確認します。車で乗り遅れた側には加算されません。
- 車の解放前後に分けて電池を拾い、解放前に必要数を全部集めた勝者だけが解除されることを確認します。
- ママイベントは発生・説得成功で解除されず、時間切れでは両陣営に解除されることを確認します。
- Steamへの送信が失敗したら、アプリ起動中は同じ統計の目標値で再試行します。アプリを終了すると未送信キューは消えます。

開発者専用セットで確認が済んだら、Steamworksで本番用セットに移して、配布用の設定で実績書き込みを有効にします。検証用の起動ファイルは配布物から外します。
