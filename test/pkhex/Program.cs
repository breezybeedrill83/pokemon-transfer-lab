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
        for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < 30; s++) {
            var pk = sav.GetBoxSlotAtIndex(b, s);
            if (pk.Species == 0) continue;
            sb.Append($"{b+1}:{s+1}:{pk.Species}:{pk.PID:X8}:{(pk.ChecksumValid?1:0)}:{(pk.IsEgg?1:0)}\n");
        }
        File.WriteAllText(path + ".pkhex.txt", sb.ToString());
    }
} else if (cmd == "conv45all") {
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < 30; s++) {
        var pk = (PK4)sav.GetBoxSlotAtIndex(b, s);
        if (pk.Species == 0) continue;
        var pk5 = pk.ConvertToPK5();
        pk5.MetDate = new DateOnly(2026, 12, 27);
        pk5.RefreshChecksum();
        Console.WriteLine($"{b+1}:{s+1}:{Hex(pk5.Data[..136])}");
    }
} else if (cmd == "conv34all") {
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < 30; s++) {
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
        for (int s = 0; s < 30; s++) {
            var pk = sav.GetBoxSlotAtIndex(b, s);
            if (pk.Species == 0) continue;
            var la = new LegalityAnalysis(pk);
            Console.WriteLine($"{b+1}:{s+1} {pk.Species} {(la.Valid ? "legal" : "ILLEGAL")}" + (la.Valid ? "" : " | " + la.Report().Replace("\n", " / ")));
        }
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
