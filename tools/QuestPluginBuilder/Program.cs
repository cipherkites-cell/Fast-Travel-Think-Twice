using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;

var output = args.Length > 0 ? args[0] : Path.GetFullPath("../../../../dist/FastTravelThinkTwice.esp");
Directory.CreateDirectory(Path.GetDirectoryName(output)!);
var modKey = ModKey.FromNameAndExtension("FastTravelThinkTwice.esp");
var mod = new SkyrimMod(modKey, SkyrimRelease.SkyrimSE, 0.94f) { IsSmallMaster = true };

static Quest CreateQuest(
    SkyrimMod mod,
    uint localFormId,
    string editorId,
    string name,
    string description,
    Quest.TypeEnum type,
    byte priority)
{
    var quest = new Quest(new FormKey(mod.ModKey, localFormId), SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Name = name,
        Description = description,
        Priority = priority,
        Type = type,
        Flags = Quest.Flag.AllowRepeatedStages
    };
    mod.Quests.Add(quest);
    return quest;
}

static void AddStage(Quest quest, ushort index, string entry, QuestLogEntry.Flag flags = default)
{
    var stage = new QuestStage { Index = index };
    stage.LogEntries.Add(new QuestLogEntry { Entry = entry, Flags = flags });
    quest.Stages.Add(stage);
}

static void AddCombatEncounterQuest(
    SkyrimMod mod,
    uint localFormId,
    string editorId,
    string name,
    string description,
    string stage10,
    string stage20,
    string stage30,
    string stage40,
    string obj10,
    string obj20)
{
    var q = CreateQuest(mod, localFormId, editorId, name, description, Quest.TypeEnum.Misc, 35);
    AddStage(q, 10, stage10);
    AddStage(q, 20, stage20);
    AddStage(q, 30, stage30, QuestLogEntry.Flag.CompleteQuest);
    AddStage(q, 40, stage40, QuestLogEntry.Flag.FailQuest);
    q.Objectives.Add(new QuestObjective { Index = 10, DisplayText = obj10 });
    q.Objectives.Add(new QuestObjective { Index = 20, DisplayText = obj20 });
}

// 0x800: Roadside Thief
var thiefQuest = CreateQuest(
    mod, 0x800, "FTTT_RoadsideThiefQuest",
    "Yol Hırsızı / Roadside Thief",
    "Yolculukta karşılaşılan hırsızı atlat veya peşine düş. / Pay off or confront the roadside thief.",
    Quest.TypeEnum.Misc, 40);
AddStage(thiefQuest, 10, "Yolculuk sırasında bir yol hırsızı önünü kesti. / A roadside thief blocked your journey.");
AddStage(thiefQuest, 20, "Hırsızla yüzleşmek için ara noktaya doğru yola çıktın. / You set out for the midpoint to confront the thief.");
AddStage(thiefQuest, 30, "Hırsızı alt ettin. / You defeated the thief.", QuestLogEntry.Flag.CompleteQuest);
AddStage(thiefQuest, 40, "Hırsızın istediği geçiş ücretini ödeyip yoluna devam ettin. / You paid the thief's toll and continued your journey.", QuestLogEntry.Flag.CompleteQuest);
AddStage(thiefQuest, 50, "Hırsıza güvenli biçimde ulaşılamadı; yolculuk devam etti. / The thief could not be reached safely; your journey continued.", QuestLogEntry.Flag.FailQuest);
thiefQuest.Objectives.Add(new QuestObjective { Index = 20, DisplayText = "Ara noktaya git ve hırsızı bul. / Reach the midpoint and find the thief." });
thiefQuest.Objectives.Add(new QuestObjective { Index = 30, DisplayText = "Hırsızı yen. / Defeat the thief." });

// 0x801: Caravan Rescue
var caravanQuest = CreateQuest(
    mod, 0x801, "FTTT_CaravanRescueQuest",
    "Kervan Kurtarma / Caravan Rescue",
    "Pusuya düşen kervanın kurtulanlarına yardım et, haydutları yen ve ödülünü al. / Help the survivors of an ambushed caravan, defeat the bandits, and claim your reward.",
    Quest.TypeEnum.SideQuest, 25);
AddStage(caravanQuest, 10, "Saldırıya uğramış bir kervan buldun. Yaralı liderle konuş. / You found an attacked caravan. Speak to its wounded leader.");
AddStage(caravanQuest, 20, "Kervana yardım etmeyi kabul ettin. Haydutları yen. / You agreed to help the caravan. Defeat the bandits.");
AddStage(caravanQuest, 30, "Haydutlar yenildi. Ödülünü almak için liderle konuş. / The bandits are defeated. Speak to the leader to collect your reward.");
AddStage(caravanQuest, 40, "Kervan kurtulanlarını kurtardın ve ödülünü aldın. / You rescued the caravan survivors and received your reward.", QuestLogEntry.Flag.CompleteQuest);
AddStage(caravanQuest, 50, "Kervan kurtulanlarını geride bıraktın. / You left the caravan survivors behind.", QuestLogEntry.Flag.FailQuest);
caravanQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Kervan lideriyle konuş / Speak to the caravan leader" });
caravanQuest.Objectives.Add(new QuestObjective { Index = 20, DisplayText = "Kervana saldıran haydutları yen / Defeat the bandits attacking the caravan" });
caravanQuest.Objectives.Add(new QuestObjective { Index = 30, DisplayText = "Ödülün için kervan liderine dön / Return to the caravan leader for your reward" });

// 0x802: Bandit Toll Ambush
AddCombatEncounterQuest(
    mod, 0x802, "FTTT_BanditTollQuest",
    "Haydut Pususu / Bandit Ambush",
    "Yol kesen haydutlarla ara noktada yüzleş. / Confront the highway bandits at the roadside stop.",
    "Haydutlara haraç ödemeyi reddettin ve ara noktaya yöneldin. / You refused the bandits' toll and headed to the roadside stop.",
    "Haydutlar pusu kurdu! Hepsini yen. / The bandits ambushed you! Defeat them all.",
    "Haydutları alt ettin. / You defeated the bandits.",
    "Haydutlara güvenli biçimde ulaşılamadı; karşılaşma atlandı. / Could not reach the bandits safely; encounter skipped.",
    "Ara noktaya git / Reach the roadside stop",
    "Haydutları yen / Defeat the bandits");

// 0x803: Wolf Pass
AddCombatEncounterQuest(
    mod, 0x803, "FTTT_WolfPassQuest",
    "Kurt Geçidi / Wolf Pack",
    "Geçidi tutan kurt sürüsünü dağıt. / Clear the wolf pack blocking the pass.",
    "İzci tutmadan kurt geçidine doğru yola çıktın. / You headed toward the wolf-infested pass without an escort.",
    "Kurt sürüsü saldırdı! Onları yen. / The wolf pack attacked! Defeat them.",
    "Kurt sürüsünü dağıttın. / You drove off the wolf pack.",
    "Kurtlarla güvenli bir karşılaşma noktası bulunamadı. / No safe encounter point was found for the wolves.",
    "Ara noktaya git / Reach the roadside stop",
    "Kurtları yen / Defeat the wolves");

// 0x804: Werewolf Hunt
AddCombatEncounterQuest(
    mod, 0x804, "FTTT_WerewolfHuntQuest",
    "Kurt Adam Avı / Werewolf on the Road",
    "Yol üzerindeki kurt adam tehdidini ortadan kaldır. / Eliminate the werewolf stalking the road.",
    "Avcı eşliği olmadan kurt adamın izini sürmeye karar verdin. / You chose to face the werewolf without a hunter's escort.",
    "Kurt adam saldırdı! Onu yen. / The werewolf attacked! Defeat it.",
    "Kurt adamı avladın. / You defeated the werewolf.",
    "Kurt adam için güvenli bir karşılaşma noktası bulunamadı. / No safe encounter point was found for the werewolf.",
    "Ara noktaya git / Reach the roadside stop",
    "Kurt adamı yen / Defeat the werewolf");

// 0x805: Night Vampire Attack
AddCombatEncounterQuest(
    mod, 0x805, "FTTT_NightVampireQuest",
    "Gece Vampir Saldırısı / Night Vampire Attack",
    "Karanlıkta pusuya yatan vampirleri yok et. / Destroy the vampires lurking in the dark.",
    "Avcı eşliği olmadan gece vampirleriyle yüzleşmeye karar verdin. / You chose to face the night vampires without an escort.",
    "Vampirler saldırdı! Onları yok et. / Vampires attacked! Destroy them.",
    "Vampirleri yok ettin. / You destroyed the vampires.",
    "Vampirler için güvenli bir karşılaşma noktası bulunamadı. / No safe encounter point was found for the vampires.",
    "Ara noktaya git / Reach the roadside stop",
    "Vampirleri yen / Defeat the vampires");

// 0x806: Civil War Skirmish
AddCombatEncounterQuest(
    mod, 0x806, "FTTT_CivilWarSkirmishQuest",
    "İç Savaş Çatışması / Civil War Skirmish",
    "Yol kenarındaki İç Savaş çatışmasına katıl. / Join the Civil War skirmish beside the road.",
    "Yol kenarındaki çatışmaya katılmak üzere ara noktaya yöneldin. / You headed toward the roadside skirmish.",
    "İmparatorluk ve Stormcloak askerleri çatışıyor! Çatışmayı bitir. / Imperial and Stormcloak soldiers are clashing! End the skirmish.",
    "Çatışma sona erdi. / The skirmish is over.",
    "Çatışma için güvenli bir karşılaşma noktası bulunamadı. / No safe encounter point was found for the skirmish.",
    "Ara noktaya git / Reach the roadside stop",
    "Çatışmadaki düşmanları yen / Defeat the combatants");

// 0x807: Roadside Discovery
var exploreQuest = CreateQuest(
    mod, 0x807, "FTTT_RoadsideDiscoveryQuest",
    "Yol Üstü Keşif / Roadside Discovery",
    "Güzergâh üzerindeki ilgi çekici noktayı keşfet. / Explore the interesting site along your route.",
    Quest.TypeEnum.Misc, 30);
AddStage(exploreQuest, 10, "Yol üzerindeki ilgi çekici noktayı incelemek için sapmaya karar verdin. / You decided to stop and explore a site along the route.");
AddStage(exploreQuest, 20, "Ara noktaya ulaştın. Etrafı keşfedebilirsin. / You arrived at the roadside site.", QuestLogEntry.Flag.CompleteQuest);
exploreQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Yol üstü noktaya ulaş / Reach the roadside site" });

// 0x808: Diverted Journey
var divertedQuest = CreateQuest(
    mod, 0x808, "FTTT_DivertedJourneyQuest",
    "Sapan Yolculuk / Diverted Journey",
    "Kapalı yol nedeniyle güvenli bir ara noktaya yönlendirildin. / The road ahead was blocked; reach the safe roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(divertedQuest, 10, "İlerideki yol kapalı olduğu için güvenli bir ara noktaya yönlendirildin. / You were diverted to a safe roadside stop due to a blocked road.");
AddStage(divertedQuest, 20, "Güvenli ara noktaya ulaştın. / You reached the safe roadside stop.", QuestLogEntry.Flag.CompleteQuest);
divertedQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Güvenli ara noktaya ulaş / Reach the safe roadside stop" });

// 0x809: Traveling Alchemist
var alchemistQuest = CreateQuest(
    mod, 0x809, "FTTT_TravelingAlchemistQuest",
    "Gezgin Simyacı / Traveling Alchemist",
    "Ara noktada bekleyen gezgin simyacıyla buluş. / Meet the traveling alchemist at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(alchemistQuest, 10, "Gezgin simyacıyla buluşmak için ara noktada durmaya karar verdin. / You decided to stop and meet the traveling alchemist.");
AddStage(alchemistQuest, 20, "Simyacıyla konuştun. / You spoke with the traveling alchemist.", QuestLogEntry.Flag.CompleteQuest);
alchemistQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Gezgin simyacıyla konuş / Speak with the traveling alchemist" });

// 0x80A: Wrecked Wagon
var wagonQuest = CreateQuest(
    mod, 0x80A, "FTTT_WreckedWagonQuest",
    "Devrilmiş Araba / Wrecked Wagon",
    "Yol kenarındaki devrilmiş tüccar arabasını incele. / Inspect the overturned merchant wagon beside the road.",
    Quest.TypeEnum.Misc, 30);
AddStage(wagonQuest, 10, "Devrilmiş tüccar arabasını incelemek için ara noktaya yöneldin. / You headed to the roadside stop to inspect the wrecked wagon.");
AddStage(wagonQuest, 20, "Devrilmiş arabaya ulaştın ve sandığı buldun. / You reached the wrecked wagon and found its chest.", QuestLogEntry.Flag.CompleteQuest);
wagonQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Devrilmiş arabayı incele / Inspect the wrecked wagon" });

// 0x80B: Storm Shelter
var shelterQuest = CreateQuest(
    mod, 0x80B, "FTTT_StormShelterQuest",
    "Fırtına Barınağı / Storm Shelter",
    "Fırtınadan korunmak için ara noktadaki barınağa sığın. / Take shelter at the roadside camp to wait out the storm.",
    Quest.TypeEnum.Misc, 30);
AddStage(shelterQuest, 10, "Fırtınadan korunmak için ara noktadaki barınağa yöneldin. / You headed to the roadside shelter camp.");
AddStage(shelterQuest, 20, "Barınağa ulaştın ve erzak buldun. / You reached the shelter camp.", QuestLogEntry.Flag.CompleteQuest);
shelterQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Barınağa ulaş / Reach the shelter camp" });

// 0x80C: Lost Supplies
var suppliesQuest = CreateQuest(
    mod, 0x80C, "FTTT_LostSuppliesQuest",
    "Kaybolan Erzak / Lost Supplies",
    "Fırtınada düşen erzak çantanı ara noktada bul. / Recover your dropped supply bag at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(suppliesQuest, 10, "Düşen erzaklarını bulmak için ara noktaya yöneldin. / You headed to the roadside stop to recover your supplies.");
AddStage(suppliesQuest, 20, "Düşen erzak sandığını buldun. / You found your dropped supply chest.", QuestLogEntry.Flag.CompleteQuest);
suppliesQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Erzak çantasını bul / Find the supply bag" });

// 0x80D: Bridge Keeper / Stolen Purse
AddCombatEncounterQuest(
    mod, 0x80D, "FTTT_BridgeKeeperQuest",
    "Köprü Geçişi / Bridge Purse",
    "Köprü bekçisinin çalınan kesesini hırsızdan geri al. / Recover the bridge keeper's stolen purse from the thief.",
    "Çalınan keseyi geri almak için ara noktaya yöneldin. / You headed to the roadside stop to recover the stolen purse.",
    "Kese hırsızı karşına çıktı! Onu alt et. / The purse thief is here! Defeat him.",
    "Hırsızı alt edip keseyi geri aldın. / You defeated the thief and recovered the purse.",
    "Hırsız izini kaybettirdi. / The thief escaped.",
    "Ara noktaya git / Reach the roadside stop",
    "Kese hırsızını yen / Defeat the purse thief");

// 0x80E: Friendly Guide
var guideQuest = CreateQuest(
    mod, 0x80E, "FTTT_FriendlyGuideQuest",
    "Dost Rehber / Friendly Guide",
    "Ara noktada bekleyen dost rehberle buluş. / Meet the friendly guide at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(guideQuest, 10, "Dost rehberle buluşmak için ara noktaya yöneldin. / You headed to meet the friendly guide.");
AddStage(guideQuest, 20, "Rehberle konuştun ve ödülünü aldın. / You spoke with the guide and received your reward.", QuestLogEntry.Flag.CompleteQuest);
guideQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Dost rehberle konuş / Speak with the friendly guide" });

// 0x80F: Hidden Cache
var cacheQuest = CreateQuest(
    mod, 0x80F, "FTTT_HiddenCacheQuest",
    "Gizli Kese / Hidden Cache",
    "Yol kenarındaki gizli zula sandığını ara noktada bul. / Find the hidden cache chest at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(cacheQuest, 10, "Gizli zulayı incelemek için ara noktaya yöneldin. / You headed to inspect the hidden cache.");
AddStage(cacheQuest, 20, "Gizli sandığı buldun. / You found the hidden cache chest.", QuestLogEntry.Flag.CompleteQuest);
cacheQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Gizli sandığı bul / Find the hidden cache" });

// 0x810: Kind Traveler
var travelerQuest = CreateQuest(
    mod, 0x810, "FTTT_KindTravelerQuest",
    "Yardımsever Yolcu / Kind Traveler",
    "Ara noktada mola veren yardımsever yolcuyla buluş. / Meet the kind traveler resting at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(travelerQuest, 10, "Yardımsever yolcuyla mola vermek için ara noktaya yöneldin. / You headed to rest with the kind traveler.");
AddStage(travelerQuest, 20, "Yolcuyla konuştun ve erzaklarını aldın. / You spoke with the traveler and received supplies.", QuestLogEntry.Flag.CompleteQuest);
travelerQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Yardımsever yolcuyla konuş / Speak with the kind traveler" });

// 0x811: Thalmor Patrol
AddCombatEncounterQuest(
    mod, 0x811, "FTTT_ThalmorPatrolQuest",
    "Thalmor Devriyesi / Thalmor Patrol",
    "Yolunu kesen Thalmor devriyesiyle yüzleş. / Confront the Thalmor patrol blocking the road.",
    "Thalmor devriyesiyle yüzleşmek için ara noktaya yöneldin. / You headed to the roadside stop to confront the Thalmor patrol.",
    "Thalmor devriyesi saldırdı! Onları alt et. / The Thalmor patrol attacked! Defeat them.",
    "Thalmor devriyesini alt ettin. / You defeated the Thalmor patrol.",
    "Thalmor devriyesiyle karşılaşılmadı. / Thalmor encounter skipped.",
    "Ara noktaya git / Reach the roadside stop",
    "Thalmor devriyesini yen / Defeat the Thalmor patrol");

// 0x812: Necromancer Ritual
AddCombatEncounterQuest(
    mod, 0x812, "FTTT_NecromancerQuest",
    "Necromancer Ayini / Necromancer Ritual",
    "Karanlıkta ayin yapan büyücü ve iskeletlerini yok et. / Disrupt the necromancer ritual in the dark.",
    "Necromancer ayinini durdurmak için ara noktaya yöneldin. / You headed to disrupt the necromancer ritual.",
    "Necromancer ve iskeletleri saldırdı! Onları yok et. / The necromancer and skeletons attacked! Destroy them.",
    "Necromancer ayinini sona erdirdin. / You ended the necromancer ritual.",
    "Ayin alanı bulunamadı. / Ritual site skipped.",
    "Ara noktaya git / Reach the roadside stop",
    "Necromancer ve iskeletleri yen / Defeat the necromancer and skeletons");

// 0x813: Frost Troll / Sabre Cat Ambush
AddCombatEncounterQuest(
    mod, 0x813, "FTTT_BeastAmbushQuest",
    "Yırtıcı Pususu / Beast Ambush",
    "Yolu tutan vahşi yaratığı alt et. / Defeat the wild beast blocking the road.",
    "Vahşi yaratıkla yüzleşmek için ara noktaya yöneldin. / You headed to face the wild beast.",
    "Vahşi yaratık saldırdı! Onu yen. / The wild beast attacked! Defeat it.",
    "Vahşi yaratığı alt ettin. / You defeated the wild beast.",
    "Yaratık izini kaybettirdi. / The beast vanished.",
    "Ara noktaya git / Reach the roadside stop",
    "Vahşi yaratığı yen / Defeat the beast");

// 0x814: Dragon Ambush
AddCombatEncounterQuest(
    mod, 0x814, "FTTT_DragonAmbushQuest",
    "Ejderha Saldırısı / Dragon Ambush",
    "Gökyüzünden inen ejderhayla savaş. / Battle the dragon descending on the road.",
    "Ejderhayla yüzleşmek için ara noktaya yöneldin. / You headed to face the dragon.",
    "Ejderha saldırdı! Onu alt et. / A dragon attacked! Slay it.",
    "Ejderhayı katlettin! / You slew the dragon!",
    "Ejderha uzaklaştı. / The dragon flew away.",
    "Ara noktaya git / Reach the roadside stop",
    "Ejderhayı yen / Slay the dragon");

// 0x815: Skooma Smuggler
var smugglerQuest = CreateQuest(
    mod, 0x815, "FTTT_SkoomaSmugglerQuest",
    "Kaçakçı / Skooma Smuggler",
    "Ara noktada bekleyen kaçakçıyla konuş. / Speak with the smuggler waiting at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(smugglerQuest, 10, "Kaçakçıyla buluşmak için ara noktaya yöneldin. / You headed to meet the smuggler.");
AddStage(smugglerQuest, 20, "Kaçakçıyla işini hallettin. / You finished dealing with the smuggler.", QuestLogEntry.Flag.CompleteQuest);
smugglerQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Kaçakçıyla konuş / Speak with the smuggler" });

// 0x816: Stray Hound
var houndQuest = CreateQuest(
    mod, 0x816, "FTTT_StrayHoundQuest",
    "Kayıp Av Köpeği / Stray Hound",
    "Yol kenarındaki kayıp köpekle ilgilen ve gizli sandığı bul. / Tend to the stray hound and find the hidden chest.",
    Quest.TypeEnum.Misc, 30);
AddStage(houndQuest, 10, "Kayıp köpeği takip etmek için ara noktaya yöneldin. / You headed to the roadside stop to follow the stray hound.");
AddStage(houndQuest, 20, "Köpekle ilgilendin ve gizli sandığı buldun. / You tended to the hound and found the chest.", QuestLogEntry.Flag.CompleteQuest);
houndQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Köpekle etkileşime geç / Interact with the stray hound" });

// 0x817: Traveling Bard
var bardQuest = CreateQuest(
    mod, 0x817, "FTTT_TravelingBardQuest",
    "Gezgin Ozan / Traveling Bard",
    "Ara noktada dinlenen gezgin ozanla konuş. / Speak with the traveling bard resting at the roadside stop.",
    Quest.TypeEnum.Misc, 30);
AddStage(bardQuest, 10, "Gezgin ozanı dinlemek için ara noktaya yöneldin. / You headed to listen to the traveling bard.");
AddStage(bardQuest, 20, "Ozanı dinledin ve hediyesini aldın. / You listened to the bard and received a gift.", QuestLogEntry.Flag.CompleteQuest);
bardQuest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Gezgin ozanla konuş / Speak with the traveling bard" });

// 0x818: Rescue Captive Family
AddCombatEncounterQuest(
    mod, 0x818, "FTTT_RescueFamilyQuest",
    "Aileyi Kurtar / Rescue Captive Family",
    "Haydutların esir aldığı anne, baba ve çocuğu kurtar. / Rescue the captive mother, father, and child from bandits.",
    "Esir aileyi kurtarmak için ara noktaya yöneldin. / You headed to the roadside stop to rescue the captive family.",
    "Haydutlar saldırıyor! Aileyi koru ve 4 haydutu yen. / Bandits are attacking! Protect the family and defeat the 4 bandits.",
    "Haydutları alt edip aileyi kurtardın! / You defeated the bandits and rescued the family!",
    "Esir aileye ulaşılamadı. / Could not reach the captive family.",
    "Ara noktaya git / Reach the roadside stop",
    "4 haydutu yen ve aileyi kurtar / Defeat the 4 bandits and save the family");

mod.WriteToBinary(output);
Console.WriteLine($"Created {output} with {mod.Quests.Count} quests.");
