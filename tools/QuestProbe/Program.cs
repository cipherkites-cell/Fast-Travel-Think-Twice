using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

if (args[0].EndsWith("Skyrim.esm", StringComparison.OrdinalIgnoreCase)) {
    var esm = SkyrimMod.CreateFromBinary(Path.GetFullPath(args[0]), SkyrimRelease.SkyrimSE);
    foreach (var id in new uint[] { 0x00023ABE, 0x00039CF4, 0x00023ABC, 0x00033844, 0x00046794, 0x000467BB, 0x000BBCD2, 0x000B5D5A }) {
        var rec = esm.Npcs.FirstOrDefault(n => n.FormKey.ID == id);
        Console.WriteLine($"0x{id:X8}: {(rec is null ? "NOT IN NPCS" : $"{rec.EditorID} ({rec.Name})")}");
    }
    Console.WriteLine("--- Child NPCs ---");
    foreach (var n in esm.Npcs.Where(n => n.Race.FormKey.ID is 0x0002C659 or 0x0002C65A or 0x0002C65B or 0x0002C65C or 0x000131F5 || (n.EditorID is not null && (n.EditorID.Contains("Child") || n.EditorID == "Braith" || n.EditorID == "LarsBattleBorn"))).Take(12)) {
        Console.WriteLine($"NPC 0x{n.FormKey.ID:X8}: {n.EditorID} ({n.Name}) Race=0x{n.Race.FormKey.ID:X8}");
    }
    return;
}
var mod = SkyrimMod.CreateFromBinary(Path.GetFullPath(args[0]), SkyrimRelease.SkyrimSE);
foreach (var q in mod.Quests) Console.WriteLine($"Quest {q.FormKey} {q.EditorID} {q.Name}");
Console.WriteLine($"Small={mod.IsSmallMaster} Master={string.Join(',', mod.ModHeader.MasterReferences.Select(m => m.Master))}");
foreach (var w in mod.Worldspaces) {
    var refs = w.SubCells.SelectMany(b => b.Items).SelectMany(sb => sb.Items).SelectMany(c => c.Persistent).ToList();
    var nearHF = refs.Where(r => r.Placement is { Position: var p } && p.X >= -35000 && p.X <= 15000 && p.Y >= -95000 && p.Y <= -60000).ToList();
    Console.WriteLine($"Worldspace {w.FormKey} {w.EditorID}: persistent={refs.Count}, nearHelgenFalkreath={nearHF.Count}");
    if (refs.Count > 0) Console.WriteLine($"  First={refs[0].FormKey} Flags=0x{refs[0].MajorRecordFlagsRaw:X} Pos={refs[0].Placement?.Position}");
    foreach (var r in nearHF.Take(5)) Console.WriteLine($"  HF: {r.FormKey} {r.EditorID} {r.Placement?.Position}");
}








