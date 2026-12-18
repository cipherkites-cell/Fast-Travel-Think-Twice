# Fast Travel Think Twice

*(Türkçe açıklama aşağıdadır / English documentation follows below)*

---

## Türkçe

**Fast Travel Think Twice**, Skyrim Special Edition (**1.5.97**) ve Anniversary Edition (**1.6.1170**, **1.7.104**) için dünya haritasından yapılan hızlı seyahati risksiz ve anlık bir ışınlanma olmaktan çıkarıp ücret, dinamik risk, ara durak karşılaşmaları ve görevlerle küçük bir maceraya dönüştüren SKSE64 eklentisidir.

### Temel Özellikler

- **Ücret ve Mesafe Hesabı:** Taban ücret + mesafeye bağlı altın ücreti. Kapalı şehirler (**Whiterun, Windhelm, Riften, Solitude, Markarth**) `parentWorld` üzerinden Tamriel koordinatlarına eşlenerek mesafe ve ara durak hesabı desteklenir.
- **Dinamik Seyahat Riski:** Mesafe, gece (20.00–06.00), yağmur/kar durumu ve aktif takipçi sayısına (her takipçi riski **%5**, en fazla **%15** düşürür) göre hesaplanır.
- **1.900 Kuru Tamriel Ara Durağı (`FastTravelThinkTwiceWaypoints.esp`):** Tüm Tamriel genelinde su seviyesinin en az 64 birim üzerinde, eğimsiz ve yürünebilir navmesh noktaları (`TopCell.Persistent`, ESL).
- **25 Seyahat Sonucu & 24 Görev (`FastTravelThinkTwice.esp`):** Tüm etkileşimli olaylar `0x800`–`0x817` görev kayıtlarıyla desteklenir; dünya içi NPC, çadır, enkaz, sandık ve düşmanlar navmesh üzerine yerleştirilir.
- **Çoklu Seçenekler ve Hitabet (`[Speech 35+]`):** Olay pencerelerinde 3–4 seçenek bulunur. Hitabet becerisi **35+** olan oyuncular Haydut Pususu, Yol Hırsızı, Köprü Geçişi, Thalmor Devriyesi ve Kaçakçı olaylarında ikna/korkutma ile ücretsiz geçiş yapabilir. Yüksek Elfler (`Altmer`) Thalmor devriyesinden ücretsiz geçebilir.
- **Olay Sonrası Devam Seçeneği:** Ara noktadaki çatışma veya NPC olayı tamamlandığında asıl hedefe hızlı seyahate devam etme ya da durduğunuz noktadan yürüyerek ilerleme seçeneği sunulur.
- **Türkçe / İngilizce MCM:** SKSE Menu Framework üzerinden tüm ayarlar, risk/ücret katsayıları, tanılama bilgileri ve 25 olayın tamamını tek tek denemek için Test Modu.

### Olaylar (25 Sonuç)

#### Düşmanca Olaylar
1. **Haydut Pususu (`0x802`):** Ücret öde, ara noktada haydutlarla savaş, geri dön veya `[Hitabet 35+]` ile ikna et.
2. **Yol Hırsızı (`0x800`):** Ücret öde, hırsızı ara noktada kovala, geri dön veya `[Hitabet 35+]` ile korkut.
3. **Kurt Geçidi (`0x803`):** İzci tut, kurt sürüsüyle savaş veya geri dön.
4. **Kurt Adam Avı (`0x804`):** Avcı tut, kurt adamla yüzleş veya geri dön.
5. **Gece Vampir Saldırısı (`0x805`):** Yalnızca 20.00–06.00 arası; avcı tut, vampirlerle savaş veya geri dön.
6. **İç Savaş Çatışması (`0x806`):** 5 İmparatorluk askeri vs 5 Stormcloak askeri; çatışmayı geç veya ara noktada savaşa katıl.
7. **Kervanı Kurtar (`0x801`):** 1 yaralı kervan lideri + 2 muhafız ve enkaz spawn olur. Yardım kabul edilince uzaktan 5 haydut (1 lider, 2 okçu, 2 savaşçı) saldırır. Lider ölürse görev başarısız olur ve ödül alınamaz; oyuncu ölürse canlandırılır, altınının %75'ini ve 2 eşyasını kaybedip rastgele bir konumdan hedefine devam eder.
8. **Thalmor Devriyesi (`0x811`):** 1 Thalmor Justiciar + 2 asker. Yüksek Elfler ücretsiz geçebilir; diğerleri rüşvet ödeyebilir, `[Hitabet 35+]` ile ikna edebilir, savaşabilir veya geri dönebilir.
9. **Necromancer Ayini (`0x812`):** Gece ağırlıklı; 1 Necromancer + 2 İskelet ve içinde dolu ruh taşları bulunan ayin sandığı.
10. **Yırtıcı Pususu (`0x813`):** Winterhold bölgesinde **Frost Troll**, diğer bölgelerde **Sabre Cat** karşılaşması.
11. **Ejderha Saldırısı (`0x814`):** Oyuncu **15. seviye ve üzerindeyse** çıkabilir; ara noktada ejderha spawn olur.

#### Beklenmedik ve Rol Yapma Olayları
12. **Fırtına Barınağı (`0x80B`):** Ara noktada bölgenin iklimine göre kar veya yağmur fırtınası başlar; çadır, uyku tulumu, erzak sandığı ve **Barınak Bekçisi** spawn olur. Bekçiyle konuşup fırtına dinene kadar dinlenebilirsiniz.
13. **Kaybolan Erzak (`0x80C`):** Ücretle yenile, ara noktada düşen erzak sandığını ara veya erzaksız devam et.
14. **Yol Üstü Keşif (`0x807`):** Ara noktada altın, iksir, maymuncuk ve mücevher içeren sandık spawn olur.
15. **Gezgin Simyacı (`0x809`):** Ara noktada spawn olan simyacıdan 1 Can + 1 Magicka + 1 Stamina iksiri paketi satın alınabilir.
16. **Devrilmiş Araba (`0x80A`):** Ara noktada araba enkazı ve içinde rastgele ganimet bulunan sandık spawn olur.
17. **Köprü Geçişi (`0x80D`):** Ücret öde, ara noktada keseyi çalan hırsızı yakala veya geri dön.
18. **Kaçakçı (`0x815`):** Ara noktadaki kaçakçıdan Skooma, maymuncuk ve yakut satın al veya `[Hitabet 35+]` ile korkutup al.

#### Olumlu Olaylar ve Diğer Sonuçlar
19. **Dost Rehber (`0x80E`):** Hemen 15 altın al veya ara noktada rehberle buluşup 15 altın + iyileştirme iksiri kazan.
20. **Gizli Kese (`0x80F`):** Ara noktada zula sandığını incele (altın, iksir, mücevher) veya hızlıca 25 altın al.
21. **Yardımsever Yolcu (`0x810`):** Hemen iksir al veya ara noktada yolcuyla mola verip iksir + erzak (ekmek, elma) al.
22. **Kayıp Av Köpeği (`0x816`):** Ara noktadaki köpekle etkileşime geçince seni gizli bir ganimet sandığına götürür.
23. **Gezgin Ozan (`0x817`):** Ara noktadaki ozana 10 altın bahşiş vererek şarkı dinleyip bal şarabı ve iksir alabilirsin.
24. **Sorunsuz Yolculuk:** Olay penceresi açılmadan normal hızlı seyahat tamamlanır.
25. **Yol Kapalı (`0x808`):** Güvenli ara noktaya sapıp seyahat ücretinin yarısını geri alabilir veya yolculuğu iptal edebilirsin.

### Kurulum
1. Skyrim SE **1.5.97** veya Skyrim AE **1.6.1170** / **1.7.104** için SKSE64, Address Library ve SKSE Menu Framework kurun.
2. `dist/` içindeki `SKSE/Plugins/FastTravelThinkTwice.dll`, `FastTravelThinkTwice.ini`, `FastTravelThinkTwice.esp` ve `FastTravelThinkTwiceWaypoints.esp` dosyalarını MO2 mod klasörünüze yerleştirin.
3. MO2'de hem `FastTravelThinkTwice.esp` hem de `FastTravelThinkTwiceWaypoints.esp` eklentilerini etkinleştirin.

---

## English

**Fast Travel Think Twice** is an SKSE64 plugin for Skyrim Special Edition (**1.5.97**) and Anniversary Edition (**1.6.1170**, **1.7.104**) that transforms world-map fast travel from an instant, risk-free teleport into a mini-adventure with travel fares, dynamic risk, 1,900 dry roadside waypoints, and full quest support—with no external Papyrus scripts.

### Key Features

- **Fare & Distance Calculation:** Base fare + per-distance gold cost. Walled cities (**Whiterun, Windhelm, Riften, Solitude, Markarth**) are mapped to Tamriel coordinates via `parentWorld` and `worldMapOffsetData` for accurate distance and midpoint routing.
- **Dynamic Travel Risk:** Calculated from distance, nighttime (20:00–06:00), rain/snow, and active followers (each active follower reduces travel risk by **5%**, up to **15%**).
- **1,900 Dry Tamriel Waypoints (`FastTravelThinkTwiceWaypoints.esp`):** Evenly distributed, flat, walkable navmesh stops at least 64 units above water (`TopCell.Persistent`, ESL-flagged).
- **25 Travel Outcomes & 24 Quests (`FastTravelThinkTwice.esp`):** Interactive events are backed by journal quests (`0x800`–`0x817`) with world-spawned NPCs, tents, wreckage, chests, and enemies on navmesh.
- **Multi-Choice Dialogs & `[Speech 35+]`:** Events offer 3–4 choices. Players with **35+ Speech** can persuade/intimidate their way past Bandit Toll, Road Thief, Bridge Keeper, Thalmor Patrol, and Smuggler encounters. High Elves (`Altmer`) can pass Thalmor patrols for free.
- **Post-Encounter Resume Prompt:** After finishing combat or NPC encounters at a midpoint, choose to **Continue to your original destination** or **Stay here and walk**.
- **Bilingual MCM (EN/TR):** Configure all costs, risk modifiers, diagnostics, and Test Mode (all 25 events selectable) via SKSE Menu Framework.

### Events (25 Outcomes)

#### Hostile Events
1. **Bandit Toll (`0x802`):** Pay toll, fight bandits at midpoint, turn back, or `[Speech 35+]` persuade.
2. **Roadside Thief (`0x800`):** Pay toll, chase thief to midpoint, turn back, or `[Speech 35+]` intimidate.
3. **Wolf Pass (`0x803`):** Hire ranger, fight wolves at midpoint, or turn back.
4. **Werewolf Hunt (`0x804`):** Hire hunter, face werewolf at midpoint, or turn back.
5. **Night Vampire Attack (`0x805`):** Nighttime only (20:00–06:00); hire hunter, fight vampires, or turn back.
6. **Civil War Skirmish (`0x806`):** 5 Imperial vs 5 Stormcloak field soldiers actively fighting each other; ride past or join the battle.
7. **Rescue Caravan (`0x801`):** Spawns 1 wounded leader + 2 guards and cart wreckage. Accepting spawns 5 distant bandits (1 chief, 2 archers, 2 warriors). If the leader dies, the quest fails with no reward; if the player falls, they are resurrected at a random discovered location losing 75% gold and 2 misc items before continuing.
8. **Thalmor Patrol (`0x811`):** 1 Thalmor Justiciar + 2 soldiers. High Elves pass freely; others can bribe, `[Speech 35+]` persuade, fight, or turn back.
9. **Necromancer Ritual (`0x812`):** Night-weighted; 1 Necromancer + 2 Skeletons and a ritual chest with filled soul gems.
10. **Beast Ambush (`0x813`):** **Frost Troll** in Winterhold, **Sabre Cat** elsewhere.
11. **Dragon Ambush (`0x814`):** Available at **Player Level 15+**; spawns a dragon at the midpoint.

#### Unexpected & Roleplay Events
12. **Storm Shelter (`0x80B`):** Forces snow or rain storm weather based on region and spawns a tent, bedroll, crate, supply chest, and **Shelter Keeper**. Resting clears the storm and grants a warm meal.
13. **Lost Supplies (`0x80C`):** Replace with gold, search for your dropped supply chest at the midpoint, or risk continuing without supplies.
14. **Roadside Discovery (`0x807`):** Spawns a lootable roadside chest with gold, potions, lockpicks, and gems.
15. **Traveling Alchemist (`0x809`):** Meet the alchemist at the midpoint to buy a bundle of 1 Health, 1 Magicka, and 1 Stamina potion.
16. **Wrecked Wagon (`0x80A`):** Spawns cart wreckage and a randomized loot chest.
17. **Bridge Toll (`0x80D`):** Pay missing toll, hunt the purse thief at the midpoint, or turn back.
18. **Skooma Smuggler (`0x815`):** Meet the smuggler to buy Skooma, lockpicks, and a ruby, or `[Speech 35+]` intimidate him.

#### Positive & Other Outcomes
19. **Friendly Guide (`0x80E`):** Take 15 gold immediately or meet the guide at the midpoint for 15 gold + a healing potion.
20. **Hidden Cache (`0x80F`):** Inspect the cache chest at the midpoint or quickly take 25 gold.
21. **Kind Traveler (`0x810`):** Accept a potion immediately or rest with the traveler for a potion + rations.
22. **Stray Hound (`0x816`):** Interact with the stray hound at the midpoint to uncover a hidden loot chest.
23. **Traveling Bard (`0x817`):** Tip 10 gold at the midpoint camp to hear a song and receive mead + a healing potion.
24. **Safe Journey:** Normal fast travel proceeds without an event dialog.
25. **Journey Diverted (`0x808`):** Divert to a safe stop with a 50% fare refund, or cancel the trip.

### Installation
1. Install SKSE64, Address Library, and SKSE Menu Framework for Skyrim SE **1.5.97** or Skyrim AE **1.6.1170** / **1.7.104**.
2. Place `FastTravelThinkTwice.dll`, `FastTravelThinkTwice.ini`, `FastTravelThinkTwice.esp`, and `FastTravelThinkTwiceWaypoints.esp` from `dist/` into your MO2 mod folder.
3. Enable both `FastTravelThinkTwice.esp` and `FastTravelThinkTwiceWaypoints.esp` in MO2.

## 中文说明

- 插件内所有玩家可见的英文文本（MCM 设置页、路费确认框、路途事件、提示通知、NPC 名称）已翻译为简体中文。
  译文集中在 `include/ChineseText.h`（按英文原文查表，`include/Localization.h` 在 `iLanguage=0` 时返回中文），
  源码里的英文原句保持不变，便于跟进上游更新；新增文本后重新生成该表即可。
- INI 中 `iLanguage=0` 为中文，`iLanguage=1` 为插件自带的土耳其语。

## Building

Push to `main` (or a `v*` tag) and GitHub Actions builds the DLL: `.github/workflows/build.yml` clones
CommonLibSSE-NG (commit `CLIB_COMMIT`) into `lib/`, configures with vcpkg and builds with MSVC, then packs
`dist/` (the ready-to-install mod folder) as `FastTravelThinkTwice.zip`. Locally, pass
`-DFTTT_COMMONLIB_SOURCE_DIR=<path to CommonLibSSE-NG>` to CMake.
