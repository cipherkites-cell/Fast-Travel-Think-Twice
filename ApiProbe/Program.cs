using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;
using System.Globalization;
CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
var mod = SkyrimMod.CreateFromBinary(args[0], SkyrimRelease.SkyrimSE);
foreach (var ws in mod.Worldspaces)
  foreach (var block in ws.SubCells) foreach (var sub in block.Items) foreach (var cell in sub.Items)
    foreach (var placed in cell.Persistent.Concat(cell.Temporary).OfType<PlacedObject>())
      if (placed.EditorID?.StartsWith("FTTT_RouteWaypoint_") == true)
        Console.WriteLine($"{ws.FormKey.ModKey}|{ws.FormKey.ID:X6}|{ws.EditorID}|{cell.FormKey.ModKey}|{cell.FormKey.ID:X6}|{cell.Grid?.Point.X}|{cell.Grid?.Point.Y}|{placed.Placement.Position.X:F1}|{placed.Placement.Position.Y:F1}|{placed.Placement.Position.Z:F1}|{placed.EditorID}");
