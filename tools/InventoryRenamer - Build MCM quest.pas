{
  Builds the MCM quest in InventoryRenamer.esp (for MCM Helper).
  Quest InventoryRenamerMCM: Start Game Enabled, script MCM_ConfigBase,
  alias PlayerAlias (forced ref PlayerRef) with script SKI_PlayerLoadGameAlias.
  Run it on any record; it finds the plugin itself.
}
unit InventoryRenamerBuildMCM;

procedure Dump(e: IInterface; indent: string);
var
  i: integer;
begin
  AddMessage(indent + Name(e) + ' = ' + GetEditValue(e));
  for i := 0 to ElementCount(e) - 1 do
    Dump(ElementByIndex(e, i), indent + '  ');
end;

function FindPlugin: IInterface;
var
  i: integer;
begin
  Result := nil;
  for i := 0 to FileCount - 1 do
    if GetFileName(FileByIndex(i)) = 'InventoryRenamer.esp' then
      Result := FileByIndex(i);
end;

function ElemOr(e: IInterface; a, b: string): IInterface;
begin
  Result := ElementByPath(e, a);
  if not Assigned(Result) then
    Result := ElementByPath(e, b);
end;

function Initialize: integer;
var
  f, g, q, al, vmad, scripts, s, aliases, va, ascripts, aso: IInterface;
begin
  Result := 0;
  f := FindPlugin;
  if not Assigned(f) then begin
    AddMessage('IR: InventoryRenamer.esp is not loaded');
    Result := 1;
    Exit;
  end;
  g := GroupBySignature(f, 'QUST');
  if not Assigned(g) or (ElementCount(g) = 0) then begin
    AddMessage('IR: no quest in InventoryRenamer.esp');
    Result := 1;
    Exit;
  end;
  q := ElementByIndex(g, 0);

  // basics
  Add(q, 'EDID', True);
  SetElementEditValues(q, 'EDID', 'InventoryRenamerMCM');
  SetElementNativeValues(q, 'DNAM\Flags', 1);  // bit 0: Start Game Enabled
  SetElementNativeValues(q, 'DNAM\Priority', 0);

  // alias 0: the player
  if not ElementExists(q, 'Aliases') then
    Add(q, 'Aliases', True);
  aliases := ElementByPath(q, 'Aliases');
  al := ElementByIndex(aliases, 0);
  if not Assigned(al) then
    al := ElementAssign(aliases, HighInteger, nil, False);
  Add(al, 'ALID', True);
  SetElementEditValues(al, 'ALID', 'PlayerAlias');
  Add(al, 'ALFR', True);
  SetElementNativeValues(al, 'ALFR', $14);  // PlayerRef in Skyrim.esm
  SetElementNativeValues(q, 'ANAM', 1);

  // scripts
  Add(q, 'VMAD', True);
  vmad := ElementByPath(q, 'VMAD');
  SetElementNativeValues(vmad, 'Version', 5);
  SetElementNativeValues(vmad, 'Object Format', 2);

  scripts := ElemOr(vmad, 'Scripts', 'Data\Scripts');
  s := ElementByIndex(scripts, 0);
  if not Assigned(s) then
    s := ElementAssign(scripts, HighInteger, nil, False);
  SetElementEditValues(s, 'ScriptName', 'MCM_ConfigBase');
  SetElementEditValues(s, 'Flags', 'Local');

  aliases := ElemOr(vmad, 'Aliases', 'Data\Aliases');
  if not Assigned(aliases) then begin
    Add(vmad, 'Aliases', True);
    aliases := ElemOr(vmad, 'Aliases', 'Data\Aliases');
  end;
  va := ElementByIndex(aliases, 0);
  if not Assigned(va) then
    va := ElementAssign(aliases, HighInteger, nil, False);
  SetElementEditValues(va, 'Object Union\Object v2\FormID', Name(q));
  SetElementNativeValues(va, 'Object Union\Object v2\Alias', 0);
  SetElementNativeValues(va, 'Version', 5);
  SetElementNativeValues(va, 'Object Format', 2);
  ascripts := ElementByPath(va, 'Alias Scripts');
  aso := ElementByIndex(ascripts, 0);
  if not Assigned(aso) then
    aso := ElementAssign(ascripts, HighInteger, nil, False);
  SetElementEditValues(aso, 'ScriptName', 'SKI_PlayerLoadGameAlias');
  SetElementEditValues(aso, 'Flags', 'Local');

  AddMessage('IR: ===== result =====');
  Dump(q, '');
  AddMessage('IR: done. Check the record, then close xEdit and save.');
end;

end.
