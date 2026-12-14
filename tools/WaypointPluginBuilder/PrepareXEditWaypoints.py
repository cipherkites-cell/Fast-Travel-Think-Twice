import csv, math, pathlib, sys
src=pathlib.Path(sys.argv[1])
out_csv=pathlib.Path(sys.argv[2])
out_pas=pathlib.Path(sys.argv[3])
rows=[]
with src.open(encoding='utf-8-sig') as f:
    for r in csv.reader(f, delimiter='|'):
        if len(r)<11 or r[1].upper()!='00003C' or r[3].lower()!='skyrim.esm':
            continue
        rows.append({'cell':int(r[4],16),'gx':int(r[5]),'gy':int(r[6]),'x':float(r[7]),'y':float(r[8]),'z':float(r[9])})
# Farthest-point sampling over the validated outdoor navmesh candidates.
chosen=[]
if rows:
    center=(sum(r['x'] for r in rows)/len(rows), sum(r['y'] for r in rows)/len(rows))
    chosen.append(max(rows,key=lambda r:(r['x']-center[0])**2+(r['y']-center[1])**2))
    while len(chosen)<min(150,len(rows)):
        remaining=[r for r in rows if r not in chosen]
        nxt=max(remaining,key=lambda r:min((r['x']-c['x'])**2+(r['y']-c['y'])**2 for c in chosen))
        chosen.append(nxt)
chosen.sort(key=lambda r:(r['gx'],r['gy']))
with out_csv.open('w',newline='',encoding='utf-8-sig') as f:
    w=csv.DictWriter(f,fieldnames=['cell','gx','gy','x','y','z']); w.writeheader(); w.writerows(chosen)
lines=["unit FTTT_CreateWaypoints;", "", "var outFile, cell, ref: IInterface;", "", "function Initialize: Integer;", "var cellID: Integer;", "begin", "  DecimalSeparator := '.';", "  outFile := AddNewFileName('FastTravelThinkTwiceWaypoints.esp');", "  if not Assigned(outFile) then begin AddMessage('Could not create waypoint plugin'); Result := 1; Exit; end;", "  AddMasterIfMissing(outFile, 'Skyrim.esm');"]
for i,r in enumerate(chosen,1):
    lines += [f"  cellID := ${r['cell']:06X};", "  cell := RecordByFormID(FileByName('Skyrim.esm'), cellID, False);", "  if Assigned(cell) then begin", "    cell := WinningOverride(cell);", "    AddRequiredElementMasters(cell, outFile, False);", "    ref := Add(cell, 'REFR', True);", f"    SetElementEditValues(ref, 'EDID', 'FTTT_RouteWaypoint_{i:03d}');", "    SetElementEditValues(ref, 'NAME', 'Skyrim.esm|0000003B');", f"    SetElementEditValues(ref, 'DATA\\Position\\X', '{r['x']:.1f}');", f"    SetElementEditValues(ref, 'DATA\\Position\\Y', '{r['y']:.1f}');", f"    SetElementEditValues(ref, 'DATA\\Position\\Z', '{r['z']:.1f}');", "  end else AddMessage('Missing Skyrim cell ' + IntToHex(cellID, 6));"]
lines += ["  SortMasters(outFile);", "  AddMessage('Created %d dry, walkable Tamriel route stops');"%len(chosen), "  Result := 0;", "end;", "", "end."]
out_pas.write_text('\n'.join(lines)+'\n',encoding='utf-8')
print(f'Candidates: {len(rows)} Tamriel dry, walkable navmesh points; selected: {len(chosen)}')
print(out_csv); print(out_pas)
