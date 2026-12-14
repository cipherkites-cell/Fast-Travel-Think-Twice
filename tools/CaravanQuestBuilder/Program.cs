using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

if (args.Length != 1) {
    Console.Error.WriteLine("Usage: CaravanQuestBuilder <FastTravelThinkTwice.esp>");
    return 2;
}

var pluginPath = Path.GetFullPath(args[0]);
var mod = SkyrimMod.CreateFromBinary(pluginPath, SkyrimRelease.SkyrimSE);
var questKey = new FormKey(mod.ModKey, 0x801);
var quest = mod.Quests.FirstOrDefault(x => x.FormKey == questKey);
if (quest is null) {
    quest = new Quest(questKey, SkyrimRelease.SkyrimSE);
    mod.Quests.Add(quest);
}

quest.EditorID = "FTTT_CaravanRescueQuest";
quest.Name = "Caravan Rescue";
quest.Description = "Help the survivors of an ambushed caravan, defeat the bandits, and claim your reward.";
quest.Type = Quest.TypeEnum.SideQuest;
quest.Priority = 25;
quest.Flags = Quest.Flag.AllowRepeatedStages;
quest.Stages.Clear();
quest.Objectives.Clear();

AddStage(quest, 10, "You found an attacked caravan. Speak to its wounded leader.");
AddStage(quest, 20, "You agreed to help the caravan. Defeat the bandits.");
AddStage(quest, 30, "The bandits are defeated. Speak to the leader to collect your reward.");
AddStage(quest, 40, "You rescued the caravan survivors and received your reward.");
AddStage(quest, 50, "You left the caravan survivors behind.");

quest.Objectives.Add(new QuestObjective { Index = 10, DisplayText = "Speak to the caravan leader" });
quest.Objectives.Add(new QuestObjective { Index = 20, DisplayText = "Defeat the bandits attacking the caravan" });
quest.Objectives.Add(new QuestObjective { Index = 30, DisplayText = "Return to the caravan leader for your reward" });

mod.WriteToBinary(pluginPath);
Console.WriteLine($"Updated {pluginPath} with {quest.EditorID} ({questKey}), 5 stages and 3 journal objectives.");
return 0;

static void AddStage(Quest quest, ushort index, string entry)
{
    var stage = new QuestStage { Index = index };
    stage.LogEntries.Add(new QuestLogEntry { Entry = entry });
    quest.Stages.Add(stage);
}
