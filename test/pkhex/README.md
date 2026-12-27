# PKHeX checker

A small program that loads saves with PKHeX.Core and prints what PKHeX sees,
so the Lab's results can be compared with PKHeX's.

Build PKHeX.Core from https://github.com/kwsch/PKHeX (`dotnet build -c Release`
in PKHeX.Core, .NET 10), then:

    dotnet build -o out -p:PKHEX_DLL=/path/to/PKHeX.Core.dll
    PKHEX_CHECK=$PWD/out/pkc python3 ../run_nds_tests.py
