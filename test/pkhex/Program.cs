using PKHeX.Core;
static string Hex(ReadOnlySpan<byte> d) => Convert.ToHexString(d);
var cmd = args[0];
EncounterEvent.RefreshMGDB();
ParseSettings.AllowEraCartGB = true;      // Game Boy cartridges, not the 3DS versions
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
} else if (cmd == "manaphy") {
    // the Manaphy Egg as PKHeX makes it, for each game and language (lib/prize.c)
    foreach (var v in new[] { GameVersion.D, GameVersion.Pt, GameVersion.HG }) foreach (var l in new[] { 1, 2, 3, 4, 5, 7 }) {
        var g = new PGT { GiftType = GiftType4.ManaphyEgg };
        var pk = g.ConvertToPKM(new SimpleTrainerInfo(v) { Language = l, OT = "MAC", TID16 = 1, SID16 = 2 }, EncounterCriteria.Unrestricted);
        Console.WriteLine($"{v} {l} {(new LegalityAnalysis(pk).Valid ? "legal" : "ILLEGAL")} {Hex(pk.Data[..136])}");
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
} else if (cmd == "walker") {
    // data for lib/walker_tables.h: every Pokewalker encounter, and its species' names in each language
    var encs = EncounterStatic4Pokewalker.GetAll(File.ReadAllBytes(args[1]));
    var seen = new SortedSet<ushort>();
    foreach (var e in encs) {
        var pk = e.ConvertToPKM(new SimpleTrainerInfo(GameVersion.HG) { Language = 2 });
        Console.WriteLine($"enc {(int)e.Course} {e.Species} {e.Level} {e.Gender} {pk.Move1} {pk.Move2} {pk.Move3} {pk.Move4} {pk.Move1_PP} {pk.Move2_PP} {pk.Move3_PP} {pk.Move4_PP} {pk.EXP}");
        seen.Add(e.Species);
    }
    foreach (var s in seen) {
        var pi = PersonalTable.HGSS[s];
        Console.WriteLine($"sp {s} {pi.Gender} {pi.Ability1} {pi.Ability2} {pi.BaseFriendship}");
        foreach (var l in new[] { 1, 2, 3, 4, 5, 7, 8 }) {
            var pk = new PK4 { Language = l }; pk.NicknameTrash.Clear();
            pk.Nickname = SpeciesName.GetSpeciesNameGeneration(s, l, 4);
            Console.WriteLine($"name {s} {l} {Hex(pk.NicknameTrash)}");
        }
    }
    var names = GameInfo.GetStrings("en").GetItemStrings(EntityContext.Gen4);
    for (int i = 0; i < names.Length; i++) Console.WriteLine($"item {i} {names[i]}");
} else if (cmd == "walkerdex") {
    // walkerdex SAVE: would PKHeX's Pokedex change if every boxed Pokemon were registered again?
    var sav = (SAV4)SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    var was = sav.General.ToArray();
    for (int b = 0; b < sav.BoxCount; b++) for (int s = 0; s < sav.BoxSlotCount; s++) {
        var pk = (PK4)sav.GetBoxSlotAtIndex(b, s);
        if (pk.Species == 0) continue;
        sav.Dex.SetDex(pk);
        for (int k = 0; k < was.Length; k++) if (was[k] != sav.General[k]) { Console.WriteLine($"{pk.Species} gender {pk.Gender}: byte {k:X} {was[k]:X2} -> {sav.General[k]:X2}"); was[k] = sav.General[k]; }
    }
    Console.WriteLine("done");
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
} else if (cmd == "tradeevos") {
    var trees = new[] { (1, EvolutionTree.Evolves1, 151), (2, EvolutionTree.Evolves2, 251), (3, EvolutionTree.Evolves3, 386), (4, EvolutionTree.Evolves4, 493), (5, EvolutionTree.Evolves5, 649) };
    foreach (var (g, t, max) in trees)
        for (ushort sp = 1; sp <= max; sp++)
            foreach (var e in t.Forward.GetForward(sp, 0).Span)
                if (e.Method.IsTrade) Console.WriteLine($"{g} {sp} {e.Species} {e.Method} {e.Argument}");
} else if (cmd == "evodata") {
    // data for lib/evo_tables.h: trade evolutions, names, learnsets, PP, abilities, move names
    var trees = new[] { (1, EvolutionTree.Evolves1, 151), (2, EvolutionTree.Evolves2, 251), (3, EvolutionTree.Evolves3, 386), (4, EvolutionTree.Evolves4, 493), (5, EvolutionTree.Evolves5, 649) };
    var involved = new SortedSet<ushort>();
    var targets = new SortedSet<ushort>();
    foreach (var (g, t, max) in trees)
        for (ushort sp = 1; sp <= max; sp++)
            foreach (var e in t.Forward.GetForward(sp, 0).Span)
                if (e.Method.IsTrade) { Console.WriteLine($"evo {g} {sp} {e.Species} {e.Method} {e.Argument}"); involved.Add(sp); involved.Add(e.Species); targets.Add(e.Species); }
    int[] langs12 = { 2, 3, 4, 5, 7 }; int[] langs3 = { 1, 2, 3, 4, 5, 7 }; int[] langs45 = { 1, 2, 3, 4, 5, 7, 8 };
    foreach (var sp in involved) {
        foreach (var l in langs12) { if (sp > 251) break;
            var n = SpeciesName.GetSpeciesNameGeneration(sp, l, 1); var b1 = new byte[11]; StringConverter1.SetString(b1, n, 10, false);
            var n2 = SpeciesName.GetSpeciesNameGeneration(sp, l, 2); var b2 = new byte[11]; StringConverter2.SetString(b2, n2, 10, l);
            if (sp <= 151) Console.WriteLine($"name 1 {l} {sp} {Hex(b1)}");
            Console.WriteLine($"name 2 {l} {sp} {Hex(b2)}"); }
        foreach (var l in langs3) { if (sp > 386) break;
            var n = SpeciesName.GetSpeciesNameGeneration(sp, l, 3); var b = new byte[10]; Array.Fill(b, (byte)0xFF);
            StringConverter3.SetString(b, n, l == 1 ? 5 : 10, l, StringConverterOption.None); Console.WriteLine($"name 3 {l} {sp} {Hex(b)}"); }
        foreach (var l in langs45) { if (sp > 493) break;
            var n = SpeciesName.GetSpeciesNameGeneration(sp, l, 4); var b = new byte[22]; StringConverter4.SetString(b, n, 10, l, StringConverterOption.ClearZero); Console.WriteLine($"name 4 {l} {sp} {Hex(b)}"); }
        foreach (var l in langs45) {
            var n = SpeciesName.GetSpeciesNameGeneration(sp, l, 5); var b = new byte[22]; StringConverter5.SetString(b, n, 10, l, StringConverterOption.ClearZero); Console.WriteLine($"name 5 {l} {sp} {Hex(b)}"); }
    }
    var srcs = new (string, ILearnSource, int)[] { ("RB", LearnSource1RB.Instance, 151), ("Y", LearnSource1YW.Instance, 151), ("GS", LearnSource2GS.Instance, 251), ("C", LearnSource2C.Instance, 251),
        ("RS", LearnSource3RS.Instance, 386), ("E", LearnSource3E.Instance, 386), ("FRLG", LearnSource3FR.Instance, 386), ("DP", LearnSource4DP.Instance, 493), ("PT", LearnSource4Pt.Instance, 493),
        ("HGSS", LearnSource4HGSS.Instance, 493), ("BW", LearnSource5BW.Instance, 649), ("B2W2", LearnSource5B2W2.Instance, 649) };
    foreach (var (name, src, max) in srcs)
        foreach (var sp in targets) { if (sp > max) continue;
            var ls = ((dynamic)src).GetLearnset(sp, (byte)0) as Learnset;
            var mv = ls.GetAllMoves(); var lv = ls.GetAllLevels();
            var parts = new List<string>(); for (int i = 0; i < mv.Length; i++) parts.Add($"{lv[i]}:{mv[i]}");
            Console.WriteLine($"learn {name} {sp} " + string.Join(",", parts)); }
    foreach (var (g, ctx, mx) in new[] { (1, EntityContext.Gen1, 165), (2, EntityContext.Gen2, 251), (3, EntityContext.Gen3, 354), (4, EntityContext.Gen4, 467), (5, EntityContext.Gen5, 559) })
        Console.WriteLine($"pp {g} " + string.Join(",", Enumerable.Range(0, mx + 1).Select(m => MoveInfo.GetPP(ctx, (ushort)m))));
    foreach (var sp in targets) {
        if (sp <= 493) { var a = PersonalTable.Pt[sp]; var h = PersonalTable.HGSS[sp]; Console.WriteLine($"abil4 {sp} {a.Ability1} {a.Ability2} {h.Ability1} {h.Ability2}"); }
        var b = PersonalTable.BW[sp]; var c = PersonalTable.B2W2[sp]; Console.WriteLine($"abil5 {sp} {b.Ability1} {b.Ability2} {b.AbilityH} {c.Ability1} {c.Ability2} {c.AbilityH}");
    }
} else if (cmd == "dexcheck") {
    // dexcheck ORIG EVOLVED b:s...: PKHeX records each evolved Pokemon in ORIG's Pokedex;
    // prints both Pokedex states for those species so they can be compared
    var orig = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    var evo = SaveUtil.GetSaveFile(File.ReadAllBytes(args[2]));
    var setdex = typeof(SaveFile).GetMethod("SetDex", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance);
    var species = new SortedSet<ushort>();
    foreach (var a in args.Skip(3)) {
        var bs = a.Split(':'); var pk = evo.GetBoxSlotAtIndex(int.Parse(bs[0]) - 1, int.Parse(bs[1]) - 1);
        setdex.Invoke(orig, new object[] { pk }); species.Add(pk.Species);
    }
    string Sig(SaveFile sv, ushort sp) {
        var t = $"{sp} caught={sv.GetCaught(sp)} seen={sv.GetSeen(sp)}";
        if (sv is SAV4 s4) t += $" g1={s4.Dex.GetSeenGenderFirst(sp)} g2={s4.Dex.GetSeenGenderSecond(sp)} lang=" + string.Concat(Enumerable.Range(0, 8).Select(i => s4.Dex.GetLanguageBitIndex(sp, i) ? "1" : "0"));
        if (sv is SAV5 s5) t += " seen=" + string.Concat(Enumerable.Range(0, 4).Select(i => s5.Zukan.GetSeen(sp, i) ? "1" : "0")) + " disp=" + string.Concat(Enumerable.Range(0, 4).Select(i => s5.Zukan.GetDisplayed(sp, i) ? "1" : "0")) + " lang=" + string.Concat(Enumerable.Range(0, 6).Select(i => s5.Zukan.GetLanguageFlag(sp, i) ? "1" : "0"));
        return t;
    }
    foreach (var sp in species) { Console.WriteLine("pkhex " + Sig(orig, sp)); Console.WriteLine("lab   " + Sig(evo, sp)); }
} else if (cmd == "legalslots") {
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    foreach (var a in args.Skip(2)) {
        var bs = a.Split(':'); var pk = sav.GetBoxSlotAtIndex(int.Parse(bs[0]) - 1, int.Parse(bs[1]) - 1);
        var la = new LegalityAnalysis(pk);
        var mv = string.Join("/", pk.Moves.Select(m => m.ToString()));
        Console.WriteLine($"{a} {pk.Species} {pk.Nickname} nick={pk.IsNicknamed} item={pk.HeldItem} abil={pk.Ability} moves={mv} {(la.Valid ? "legal" : "ILLEGAL | " + la.Report().Replace("\n", " / "))}");
    }
} else if (cmd == "prep") {
    // prep SAVE OUT set:b:s:item:level ... clear:species ... : test fixtures made by PKHeX
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    foreach (var a in args.Skip(3)) {
        var w = a.Split(':');
        if (w[0] == "set") {
            int b = int.Parse(w[1]) - 1, sl = int.Parse(w[2]) - 1;
            var pk = sav.GetBoxSlotAtIndex(b, sl);
            if (pk is PK1 p1) p1.CatchRate = (byte)int.Parse(w[3]); else pk.HeldItem = int.Parse(w[3]);
            if (w.Length > 4 && int.Parse(w[4]) > 0) { pk.CurrentLevel = (byte)int.Parse(w[4]); if (pk is PK1 q) q.Stat_LevelBox = pk.CurrentLevel; if (pk is PK2 q2) q2.Stat_Level = pk.CurrentLevel; }
            pk.RefreshChecksum();
            sav.SetBoxSlotAtIndex(pk, b, sl, EntityImportSettings.Verbatim);
        } else if (w[0] == "clear") {
            var sp = ushort.Parse(w[1]);
            sav.SetCaught(sp, false); sav.SetSeen(sp, false);
            if (sav is SAV4 s4) { s4.Dex.SetSeenGenderFirst(sp, 0); s4.Dex.SetSeenGenderSecond(sp, 0); for (int i = 0; i < 8; i++) s4.Dex.SetLanguageBitIndex(sp, i, false); }
            if (sav is SAV5 s5) { s5.Zukan.ClearSeen(sp); s5.Zukan.SetCaught(sp, false); s5.Zukan.ClearDisplayed(sp); s5.Zukan.SetAllLanguage(sp, false); }
        }
    }
    File.WriteAllBytes(args[2], sav.Write().ToArray());
} else if (cmd == "summary") {
    var sav = SaveUtil.GetSaveFile(File.ReadAllBytes(args[1]));
    for (int b = 0; b < sav.BoxCount; b++) for (int sl = 0; sl < sav.BoxSlotCount; sl++) {
        var pk = sav.GetBoxSlotAtIndex(b, sl);
        if (pk.Species == 0) continue;
        if (!pk.ChecksumValid) { Console.WriteLine($"{b+1}:{sl+1} bad"); continue; }
        pk.ResetPartyStats();
        int g = pk.Format;
        var st = new[] { pk.Stat_HPMax, pk.Stat_ATK, pk.Stat_DEF, pk.Stat_SPE, pk.Stat_SPA, pk.Stat_SPD };
        var iv = new[] { pk.IV_HP, pk.IV_ATK, pk.IV_DEF, pk.IV_SPE, pk.IV_SPA, pk.IV_SPD };
        var ev = new[] { pk.EV_HP, pk.EV_ATK, pk.EV_DEF, pk.EV_SPE, pk.EV_SPA, pk.EV_SPD };
        if (g == 1) { st[5] = -1; iv[5] = -1; ev[5] = -1; }
        var pps = new[] { pk.Move1_PP, pk.Move2_PP, pk.Move3_PP, pk.Move4_PP }; var ups = new[] { pk.Move1_PPUps, pk.Move2_PPUps, pk.Move3_PPUps, pk.Move4_PPUps }; var mvs = new[] { pk.Move1, pk.Move2, pk.Move3, pk.Move4 };
        var mv = string.Join(",", Enumerable.Range(0, 4).Select(i => $"{mvs[i]}/{pps[i]}/{ups[i]}"));
        string extra = g >= 3 ? $" nat={(int)pk.Nature} abil={pk.Ability} ball={pk.Ball} lang={pk.Language} ver={(int)pk.Version} metlv={pk.MetLevel} gender={pk.Gender} shiny={(pk.IsShiny?1:0)} sid={pk.SID16}" : g == 2 ? $" gender={pk.Gender} shiny={(pk.IsShiny?1:0)}" : "";
        string fr = g >= 2 ? $" fr={pk.CurrentFriendship}" : "";
        Console.WriteLine($"{b+1}:{sl+1} sp={pk.Species} egg={(pk.IsEgg?1:0)} lv={pk.CurrentLevel} exp={pk.EXP} item={pk.HeldItem} tid={pk.TID16}{fr}{extra} mv={mv} st={string.Join(",", st)} iv={string.Join(",", iv)} ev={string.Join(",", ev)} | {pk.Nickname} | {pk.OriginalTrainerName}");
    }
} else if (cmd == "formstats") {
    for (ushort sp = 1; sp <= 649; sp++) {
        var b = PersonalTable.B2W2[sp];
        for (byte f = 1; f < b.FormCount; f++) {
            var e = PersonalTable.B2W2.GetFormEntry(sp, f);
            if (e.HP != b.HP || e.ATK != b.ATK || e.DEF != b.DEF || e.SPE != b.SPE || e.SPA != b.SPA || e.SPD != b.SPD)
                Console.WriteLine($"{sp} {f} {e.HP} {e.ATK} {e.DEF} {e.SPE} {e.SPA} {e.SPD}");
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
