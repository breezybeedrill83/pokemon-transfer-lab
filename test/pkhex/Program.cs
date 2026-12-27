using PKHeX.Core;
static string Hex(ReadOnlySpan<byte> d) => Convert.ToHexString(d);
var cmd = args[0];
if (cmd == "verify") {
    // verify SAVE...: checksums and every box slot (species pid) for comparison
    foreach (var path in args.Skip(1)) {
        var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(path)) ?? throw new Exception("not a save " + path);
        Console.WriteLine($"{path} {sav.Version} checksums={(sav.ChecksumsValid ? "valid" : "INVALID")}");
        Console.WriteLine(sav.ChecksumInfo.Replace("\n", " | "));
        var sb = new System.Text.StringBuilder();
        for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < sav.BoxSlotCount; s++) {
            var pk = sav.GetBoxSlotAtIndex(b, s);
            if (pk.Species == 0) continue;
            sb.Append($"{b+1}:{s+1}:{pk.Species}:{pk.PID:X8}:{(pk.ChecksumValid?1:0)}:{(pk.IsEgg?1:0)}\n");
        }
        File.WriteAllText(path + ".pkhex.txt", sb.ToString());
    }
} else if (cmd == "conv45all") {
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < sav.BoxSlotCount; s++) {
        var pk = (PK4)sav.GetBoxSlotAtIndex(b, s);
        if (pk.Species == 0) continue;
        var pk5 = pk.ConvertToPK5();
        pk5.MetDate = new DateOnly(2026, 12, 27);
        pk5.RefreshChecksum();
        Console.WriteLine($"{b+1}:{s+1}:{Hex(pk5.Data[..136])}");
    }
} else if (cmd == "conv34all") {
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < sav.BoxSlotCount; s++) {
        var pk = (PK3)sav.GetBoxSlotAtIndex(b, s);
        if (pk.Species == 0) continue;
        var pk4 = pk.ConvertToPK4();
        pk4.MetDate = new DateOnly(2026, 12, 27);
        pk4.RefreshChecksum();
        Console.WriteLine($"{b+1}:{s+1}:{Hex(pk4.Data[..136])}");
    }
} else if (cmd == "legal") {
    // legal SAVE BOX...: legality of each Pokemon in those boxes
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    foreach (var bs in args.Skip(2)) { int b = int.Parse(bs) - 1;
        for (int s = 0; s < sav.BoxSlotCount; s++) {
            var pk = sav.GetBoxSlotAtIndex(b, s);
            if (pk.Species == 0) continue;
            var la = new LegalityAnalysis(pk);
            Console.WriteLine($"{b+1}:{s+1} {pk.Species} {(la.Valid ? "legal" : "ILLEGAL")}" + (la.Valid ? "" : " | " + la.Report().Replace("\n", " / ")));
        }
    }
} else if (cmd == "conv12all") {
    // Time Capsule: every Pokemon of a Gen 1 save as PK2, or of a Gen 2 save as PK1
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < sav.BoxSlotCount; s++) {
        var pk = sav.GetBoxSlotAtIndex(b, s);
        if (pk.Species == 0) continue;
        if (pk is PK1 p1) { var c = p1.ConvertToPK2(); Console.WriteLine($"{b+1}:{s+1}:{Hex(c.Data[..32])}:{Hex(c.OriginalTrainerTrash)}:{Hex(c.NicknameTrash)}"); }
        else if (pk is PK2 p2) { var c = p2.ConvertToPK1(); Console.WriteLine($"{b+1}:{s+1}:{Hex(c.Data[..33])}:{Hex(c.OriginalTrainerTrash)}:{Hex(c.NicknameTrash)}"); }
    }
} else if (cmd == "bags") {
    // bags SAVE: each pouch (type offset capacity max) with its legal items and contents
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    var bag = sav.Inventory;
    var fo = typeof(InventoryPouch).GetField("Offset", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance);
    Console.WriteLine($"game {sav.Version}");
    foreach (var p in bag.Pouches) {
        Console.WriteLine($"pouch {p.Type} {fo.GetValue(p)} {p.Items.Length} {p.MaxCount}");
        Console.WriteLine("legal " + string.Join(",", p.GetAllItems().ToArray()));
        Console.WriteLine("have " + string.Join(",", p.Items.Where(i => i.Count > 0).Select(i => $"{i.Index}x{i.Count}")));
    }
} else if (cmd == "conv45") {
    // conv45 SAVE BOX SLOT: print PKHeX's PK5 (decrypted) for that Gen 4 slot
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    var pk = (PK4)sav.GetBoxSlotAtIndex(int.Parse(args[2]) - 1, int.Parse(args[3]) - 1);
    var pk5 = pk.ConvertToPK5();
    pk5.MetDate = new DateOnly(2026, 12, 27);
    pk5.RefreshChecksum();
    Console.WriteLine(Hex(pk5.Data[..136]));
    Console.WriteLine($"{pk5.Species} {pk5.Nickname} {pk5.OriginalTrainerName} lv{pk5.CurrentLevel} met{pk5.MetLevel}");
}
