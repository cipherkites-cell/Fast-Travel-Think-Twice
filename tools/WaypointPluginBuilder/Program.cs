using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;
using Noggog;

if (args.Length == 3 && args[0] == "--tamriel-grid") {
    var skyrimPath = Path.GetFullPath(args[1]);
    var gridOut = Path.GetFullPath(args[2]);
    Directory.CreateDirectory(Path.GetDirectoryName(gridOut)!);

    var skyrim = SkyrimMod.CreateFromBinary(skyrimPath, SkyrimRelease.SkyrimSE);
    var tamrielKey = new FormKey(skyrim.ModKey, 0x00003Cu);
    var skyrimTamriel = skyrim.Worldspaces.FirstOrDefault(w => w.FormKey == tamrielKey)
        ?? throw new InvalidOperationException("Tamriel worldspace not found in Skyrim.esm");

    var outMod = new SkyrimMod(ModKey.FromNameAndExtension("FastTravelThinkTwiceWaypoints.esp"), SkyrimRelease.SkyrimSE) {
        IsSmallMaster = true
    };
    var outTamriel = skyrimTamriel.DeepCopy(new Worldspace.TranslationMask(true) {
        SubCells = false,
        TopCell = false,
        LargeReferences = false
    });
    outTamriel.IsCompressed = false;
    if (skyrimTamriel.TopCell is not null) {
        outTamriel.TopCell = skyrimTamriel.TopCell.DeepCopy(new Cell.TranslationMask(true) {
            Persistent = false,
            Temporary = false,
            NavigationMeshes = false,
            Landscape = false,
            OcclusionData = false,
            MaxHeightData = false
        });
        outTamriel.TopCell.IsCompressed = false;
    } else {
        throw new InvalidOperationException("Tamriel TopCell not found in Skyrim.esm");
    }
    outMod.Worldspaces.Add(outTamriel);

    var xMarker = new FormKey(skyrim.ModKey, 0x3Bu);
    var allPoints = new List<(int gx, int gy, P3Float point)>();
    foreach (var block in skyrimTamriel.SubCells) {
        foreach (var subBlock in block.Items) {
            foreach (var sourceCell in subBlock.Items) {
                if (sourceCell.Grid is null || sourceCell.NavigationMeshes.Count == 0) continue;
                if (!TryFindNavmeshPoint(sourceCell, out var point)) continue;
                allPoints.Add((sourceCell.Grid.Point.X, sourceCell.Grid.Point.Y, point));
            }
        }
    }

    // Evenly sample up to 1900 points across all of Tamriel so ESL FormID limit (2048) is respected
    // while covering every region (Helgen, Ivarstead, Windhelm, Whiterun, etc.).
    const int maxEslWaypoints = 1900;
    allPoints.Sort((a, b) => a.gx != b.gx ? a.gx.CompareTo(b.gx) : a.gy.CompareTo(b.gy));
    var selectedPoints = new List<P3Float>();
    if (allPoints.Count <= maxEslWaypoints) {
        selectedPoints.AddRange(allPoints.Select(p => p.point));
    } else {
        for (int i = 0; i < maxEslWaypoints; i++) {
            int srcIdx = (int)((long)i * allPoints.Count / maxEslWaypoints);
            selectedPoints.Add(allPoints[srcIdx].point);
        }
    }

    var idx = 0u;
    foreach (var point in selectedPoints) {
        var placed = new PlacedObject(new FormKey(outMod.ModKey, 0x800u + idx), SkyrimRelease.SkyrimSE) {
            EditorID = $"FTTT_RouteWaypoint_{idx + 1:D4}",
            MajorRecordFlagsRaw = 0x00000400, // Persistent
            Base = new FormLinkNullable<IPlaceableObjectGetter>(xMarker),
            Placement = new Placement { Position = point, Rotation = new P3Float(0, 0, 0) }
        };
        outTamriel.TopCell.Persistent.Add(placed);
        idx++;
    }

    foreach (var rec in outMod.EnumerateMajorRecords()) {
        rec.IsCompressed = false;
    }
    outMod.WriteToBinary(gridOut);
    File.WriteAllText(Path.ChangeExtension(gridOut, ".manifest"), $"first=0x800\ncount={idx}\n");
    Console.WriteLine($"Created {gridOut}: {idx} dry Tamriel grid waypoints (ESL={outMod.IsSmallMaster}).");
    return 0;
}

if (args.Length == 4 && args[0] == "--curated") {
    var skyrimPath = Path.GetFullPath(args[1]);
    var csvPath = Path.GetFullPath(args[2]);
    var curatedOut = Path.GetFullPath(args[3]);
    Directory.CreateDirectory(Path.GetDirectoryName(curatedOut)!);

    var skyrim = SkyrimMod.CreateFromBinary(skyrimPath, SkyrimRelease.SkyrimSE);
    var tamrielKey = new FormKey(skyrim.ModKey, 0x00003Cu);
    var skyrimTamriel = skyrim.Worldspaces.FirstOrDefault(w => w.FormKey == tamrielKey)
        ?? throw new InvalidOperationException("Tamriel worldspace not found in Skyrim.esm");

    var cellByKey = new Dictionary<FormKey, (ICellGetter Cell, CellGrid Grid)>();
    foreach (var block in skyrimTamriel.SubCells) {
        foreach (var subBlock in block.Items) {
            foreach (var cell in subBlock.Items) {
                if (cell.Grid is not null) {
                    cellByKey[cell.FormKey] = (cell, cell.Grid);
                }
            }
        }
    }

    var outMod = new SkyrimMod(ModKey.FromNameAndExtension("FastTravelThinkTwiceWaypoints.esp"), SkyrimRelease.SkyrimSE) {
        IsSmallMaster = true
    };
    var outTamriel = skyrimTamriel.DeepCopy(new Worldspace.TranslationMask(true) {
        SubCells = false,
        TopCell = false,
        LargeReferences = false
    });
    outTamriel.IsCompressed = false;
    outMod.Worldspaces.Add(outTamriel);

    var xMarker = new FormKey(skyrim.ModKey, 0x3Bu);
    var lines = File.ReadAllLines(csvPath).Skip(1).Where(l => !string.IsNullOrWhiteSpace(l)).ToArray();
    var idx = 0u;
    foreach (var line in lines) {
        var parts = line.Split(',');
        if (parts.Length < 6) continue;
        var cellId = uint.Parse(parts[0]);
        var x = float.Parse(parts[3], System.Globalization.CultureInfo.InvariantCulture);
        var y = float.Parse(parts[4], System.Globalization.CultureInfo.InvariantCulture);
        var z = float.Parse(parts[5], System.Globalization.CultureInfo.InvariantCulture);
        var cellKey = new FormKey(skyrim.ModKey, cellId);
        if (!cellByKey.TryGetValue(cellKey, out var found)) continue;

        var gx = found.Grid.Point.X;
        var gy = found.Grid.Point.Y;
        var blockX = (short)(gx >> 5);
        var blockY = (short)(gy >> 5);
        var subBlockX = (short)(gx >> 3);
        var subBlockY = (short)(gy >> 3);

        var outBlock = outTamriel.SubCells.FirstOrDefault(b => b.BlockNumberX == blockX && b.BlockNumberY == blockY);
        if (outBlock is null) {
            outBlock = new WorldspaceBlock { BlockNumberX = blockX, BlockNumberY = blockY };
            outTamriel.SubCells.Add(outBlock);
        }
        var outSubBlock = outBlock.Items.FirstOrDefault(b => b.BlockNumberX == subBlockX && b.BlockNumberY == subBlockY);
        if (outSubBlock is null) {
            outSubBlock = new WorldspaceSubBlock { BlockNumberX = subBlockX, BlockNumberY = subBlockY };
            outBlock.Items.Add(outSubBlock);
        }
        var outCell = outSubBlock.Items.FirstOrDefault(c => c.FormKey == cellKey);
        if (outCell is null) {
            outCell = found.Cell.DeepCopy(new Cell.TranslationMask(true) {
                Persistent = false,
                Temporary = false,
                NavigationMeshes = false,
                Landscape = false,
                OcclusionData = false,
                MaxHeightData = false
            });
            outCell.IsCompressed = false;
            outSubBlock.Items.Add(outCell);
        }
        var placed = new PlacedObject(new FormKey(outMod.ModKey, 0x800u + idx), SkyrimRelease.SkyrimSE) {
            EditorID = $"FTTT_RouteWaypoint_{idx + 1:D3}",
            Base = new FormLinkNullable<IPlaceableObjectGetter>(xMarker),
            Placement = new Placement { Position = new P3Float(x, y, z), Rotation = new P3Float(0, 0, 0) }
        };
        outCell.Persistent.Add(placed);
        idx++;
    }

    foreach (var rec in outMod.EnumerateMajorRecords()) {
        rec.IsCompressed = false;
    }
    outMod.WriteToBinary(curatedOut);
    File.WriteAllText(Path.ChangeExtension(curatedOut, ".manifest"), $"first=0x800\ncount={idx}\n");
    Console.WriteLine($"Created {curatedOut}: {idx} curated dry Tamriel waypoints (ESL={outMod.IsSmallMaster}).");
    return 0;
}

if (args.Length != 2) {
    Console.Error.WriteLine("Usage: WaypointPluginBuilder <output.esp> <ordered-plugin-path-list.txt>");
    return 2;
}

var outputPath = Path.GetFullPath(args[0]);
var sourcePaths = File.ReadAllLines(Path.GetFullPath(args[1])).Where(line => !string.IsNullOrWhiteSpace(line)).Select(Path.GetFullPath).ToArray();
Directory.CreateDirectory(Path.GetDirectoryName(outputPath)!);
var mod = new SkyrimMod(ModKey.FromNameAndExtension("FastTravelThinkTwiceWaypoints.esp"), SkyrimRelease.SkyrimSE);
// Keep the reference physically invisible. The MapMarker base form has Marker_Map.NIF,
// which renders in every cell when used for a dense hidden waypoint network.
var markerBase = new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x3B); // XMarker
var candidatePoints = new Dictionary<(FormKey Worldspace, FormKey Cell), (Cell Source, CellGrid Grid, P3Float Position)>();
var worldspaceTemplates = new Dictionary<FormKey, Worldspace>();
var inspectedPlugins = 0;
foreach (var sourcePath in sourcePaths) {
    if (!File.Exists(sourcePath) || !HasWorldspaceGroup(sourcePath)) {
        continue;
    }
    try {
        var source = SkyrimMod.CreateFromBinary(sourcePath, SkyrimRelease.SkyrimSE);
        foreach (var sourceWorldspace in source.Worldspaces) {
            worldspaceTemplates[sourceWorldspace.FormKey] = sourceWorldspace;
            foreach (var sourceBlock in sourceWorldspace.SubCells) {
                foreach (var sourceSubBlock in sourceBlock.Items) {
                    foreach (var sourceCell in sourceSubBlock.Items) {
                        if (sourceCell.Grid is null || sourceCell.NavigationMeshes.Count == 0 ||
                            !TryFindNavmeshPoint(sourceCell, out var point)) {
                            continue;
                        }
                        candidatePoints[(sourceWorldspace.FormKey, sourceCell.FormKey)] = (sourceCell, sourceCell.Grid, point);
                    }
                }
            }
        }
        inspectedPlugins++;
        if (inspectedPlugins % 25 == 0) {
            Console.WriteLine($"Read worldspace/navmesh data from {inspectedPlugins} plugins; waypoint cells so far: {candidatePoints.Count}.");
            GC.Collect();
        }
    } catch (Exception ex) {
        Console.Error.WriteLine($"Skipped {Path.GetFileName(sourcePath)}: {ex.Message}");
    }
}

var worldspaceOverrides = new Dictionary<FormKey, Worldspace>();
var cellCount = 0;
var pointCount = 0;
var firstWaypointFormID = 0x800u;
foreach (var ((worldspaceKey, cellKey), (sourceCell, grid, point)) in candidatePoints) {
    if (!worldspaceOverrides.TryGetValue(worldspaceKey, out var outputWorldspace)) {
        outputWorldspace = new Worldspace(worldspaceKey, SkyrimRelease.SkyrimSE);
        if (worldspaceTemplates.TryGetValue(worldspaceKey, out var worldspaceTemplate)) {
            CopyRecordProperties(worldspaceTemplate, outputWorldspace, "FormKey", "EditorID", "IsCompressed", "SubCells", "TopCell", "LargeReferences", "MaxHeight", "OffsetData");
            outputWorldspace.IsCompressed = false;
        }
        mod.Worldspaces.Add(outputWorldspace);
        worldspaceOverrides.Add(worldspaceKey, outputWorldspace);
    }
    var gx = grid.Point.X;
    var gy = grid.Point.Y;
    var blockX = (short)(gx >> 5);
    var blockY = (short)(gy >> 5);
    var subBlockX = (short)(gx >> 3);
    var subBlockY = (short)(gy >> 3);
    var outputBlock = outputWorldspace.SubCells.FirstOrDefault(b => b.BlockNumberX == blockX && b.BlockNumberY == blockY);
    if (outputBlock is null) {
        outputBlock = new WorldspaceBlock { BlockNumberX = blockX, BlockNumberY = blockY };
        outputWorldspace.SubCells.Add(outputBlock);
    }
    var outputSubBlock = outputBlock.Items.FirstOrDefault(b => b.BlockNumberX == subBlockX && b.BlockNumberY == subBlockY);
    if (outputSubBlock is null) {
        outputSubBlock = new WorldspaceSubBlock { BlockNumberX = subBlockX, BlockNumberY = subBlockY };
        outputBlock.Items.Add(outputSubBlock);
    }
    var outputCell = outputSubBlock.Items.FirstOrDefault(c => c.FormKey == cellKey);
    if (outputCell is null) {
        outputCell = new Cell(cellKey, SkyrimRelease.SkyrimSE);
        CopyRecordProperties(sourceCell, outputCell, "FormKey", "EditorID", "IsCompressed", "Persistent", "Temporary", "NavigationMeshes", "Landscape", "OcclusionData", "MaxHeightData", "LNAM", "XWCN", "XWCS");
        outputCell.IsCompressed = false;
        outputCell.Grid = new CellGrid { Point = grid.Point };
        outputSubBlock.Items.Add(outputCell);
        cellCount++;
    }
    var placed = new PlacedObject(mod.GetNextFormKey(), SkyrimRelease.SkyrimSE) {
        EditorID = $"FTTT_RouteWaypoint_{pointCount + 1:D5}",
        Base = new FormLinkNullable<IPlaceableObjectGetter>(markerBase),
        Placement = new Placement { Position = point, Rotation = new P3Float(0, 0, 0) }
    };
    outputCell.Persistent.Add(placed);
    pointCount++;
}

Console.WriteLine($"Compressed output records: worldspaces={mod.Worldspaces.Count(w => w.IsCompressed)}, cells={mod.Worldspaces.SelectMany(w => w.SubCells).SelectMany(b => b.Items).SelectMany(b => b.Items).Count(c => c.IsCompressed)}");
foreach (var record in mod.EnumerateMajorRecords()) {
    record.IsCompressed = false;
}
mod.WriteToBinary(outputPath);
File.WriteAllText(Path.ChangeExtension(outputPath, ".manifest"), $"first=0x{firstWaypointFormID:X}\ncount={pointCount}\n");
Console.WriteLine($"Created {outputPath}: {pointCount} hidden navmesh waypoints in {cellCount} cells across {worldspaceOverrides.Count} worldspaces.");
return 0;

static void CopyRecordProperties<TSource, TDestination>(TSource source, TDestination destination, params string[] excluded)
{
    var excludedNames = excluded.ToHashSet(StringComparer.Ordinal);
    foreach (var sourceProperty in typeof(TSource).GetProperties()) {
        if (excludedNames.Contains(sourceProperty.Name) || !sourceProperty.CanRead) {
            continue;
        }
        var destinationProperty = typeof(TDestination).GetProperty(sourceProperty.Name);
        if (destinationProperty?.CanWrite != true || !destinationProperty.PropertyType.IsAssignableFrom(sourceProperty.PropertyType)) {
            continue;
        }
        destinationProperty.SetValue(destination, sourceProperty.GetValue(source));
    }
}

static bool HasWorldspaceGroup(string path)
{
    using var stream = File.OpenRead(path);
    Span<byte> window = stackalloc byte[4];
    var offset = 0;
    while (true) {
        var value = stream.ReadByte();
        if (value < 0) return false;
        window[offset++ & 3] = (byte)value;
        if (offset >= 4 && window[(offset - 4) & 3] == (byte)'W' && window[(offset - 3) & 3] == (byte)'R' &&
            window[(offset - 2) & 3] == (byte)'L' && window[(offset - 1) & 3] == (byte)'D') return true;
    }
}

static bool TryFindNavmeshPoint(Cell cell, out P3Float result)
{
    result = default;
    var grid = cell.Grid!.Point;
    var centerX = (grid.X + 0.5f) * 4096.0f;
    var centerY = (grid.Y + 0.5f) * 4096.0f;
    var best = float.MaxValue;
    var found = false;

    foreach (var navmesh in cell.NavigationMeshes) {
        var data = navmesh.Data;
        if (data is null) {
            continue;
        }
        foreach (var triangle in data.Triangles) {
            var ix = triangle.Vertices.X;
            var iy = triangle.Vertices.Y;
            var iz = triangle.Vertices.Z;
            if (ix < 0 || iy < 0 || iz < 0 || ix >= data.Vertices.Count || iy >= data.Vertices.Count || iz >= data.Vertices.Count) {
                continue;
            }
            var a = data.Vertices[ix];
            var b = data.Vertices[iy];
            var c = data.Vertices[iz];
            var x = (a.X + b.X + c.X) / 3.0f;
            var y = (a.Y + b.Y + c.Y) / 3.0f;
            var z = (a.Z + b.Z + c.Z) / 3.0f;
            var abx = b.X - a.X;
            var aby = b.Y - a.Y;
            var abz = b.Z - a.Z;
            var acx = c.X - a.X;
            var acy = c.Y - a.Y;
            var acz = c.Z - a.Z;
            var normalX = aby * acz - abz * acy;
            var normalY = abz * acx - abx * acz;
            var normalZ = abx * acy - aby * acx;
            var normalLength = MathF.Sqrt(normalX * normalX + normalY * normalY + normalZ * normalZ);
            // Avoid steep mountain faces and underwater navmesh triangles so
            // generated roadside stops remain walkable encounter ground.
            var minX = grid.X * 4096.0f;
            var minY = grid.Y * 4096.0f;
            var hasWater = cell.Flags.HasFlag(Cell.Flag.HasWater);
            var waterHeight = cell.WaterHeight;
            var underWater = hasWater && waterHeight is float wh && float.IsFinite(wh) && wh > -30000.0f && wh < 30000.0f && z < wh + 64.0f;
            if (x < minX + 128.0f || x > minX + 3968.0f ||
                y < minY + 128.0f || y > minY + 3968.0f ||
                normalLength < 0.001f || MathF.Abs(normalZ) / normalLength < 0.80f ||
                underWater) {
                continue;
            }
            var dx = x - centerX;
            var dy = y - centerY;
            var distance = dx * dx + dy * dy;
            if (distance < best) {
                best = distance;
                result = new P3Float(x, y, z + 8.0f);
                found = true;
            }
        }
    }
    return found;
}















