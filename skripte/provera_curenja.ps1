<#
Provera curenja memorije i handle-ova. Pokrece se preko pokreni_proveru_curenja.bat, kao
administrator, jer gflags menja podesavanje za Cvor.exe.

Pokrece svih 6 procesa sa dijagrama 1 (konfiguracija\primer.txt), sa kracim rokovima T i R i sa
iskljucenim Potrosacem D, da bi se proverio i put zahteva kojima istekne rok. Zatim:

  zagrevanje   -> snimak 1 -> prvo opterecenje -> snimak 2 -> drugo opterecenje -> snimak 3

Svako opterecenje je -Klijenata pokretanja programa Izvor, svako sa svojom vezom i -Zahteva
zahteva za razne delove stabla. Pre svakog snimka se ceka da sistem zavrsi sve zahteve.

Alat UMDH pravi snimke svih zauzetih blokova na heap-u i poredi susedna dva. Svaki BackTrace u
izvestaju je jedno mesto u programu koje zauzima memoriju. Mesto koje curi raste u oba poredjenja,
jer su opterecenja ista. Zato je ishod PROVERITI cim bar jedno mesto ili broj handle-ova poraste
oba puta, bez obzira na to koliko. Rast samo u prvom poredjenju su baferi koji su jednom
prosireni i posle se koriste ponovo.

Rezultati su u rezultati\umdh-<datum i vreme>:
  izvestaj.txt, izvestaj.csv     zbirna tabela, i razlog ako provera nije uspela
  <id>-razlika-1.txt, -2.txt     UMDH poredjenja snimaka 1-2 i 2-3 za svaki cvor
  <id>-stanje.txt                sva zauzeta memorija u snimku 3, sa nazivima funkcija
  snimci\                        ceo sadrzaj snimaka, konfiguracija i ispisi procesa

UMDH iz SDK-a za Windows 11 ima gresku i ne vidi mesta zauzimanja memorije, pa treba koristiti
Debugging Tools iz SDK-a za Windows 10 i zadati njihov folder sa -Alati. Objasnjenje:
https://learn.microsoft.com/en-us/troubleshoot/windows/win32/umdh-windows-11-sdk-not-work-fine

Pracenje memorije za Cvor.exe se na kraju vraca u stanje u kom je bilo pre pokretanja.
#>
param(
    [ValidateSet('Debug', 'Release')] [string] $Verzija = 'Release',
    [int] $Klijenata = 20,
    [int] $Zahteva = 1000,
    [int] $NajduzeSekundi = 600,     # najduze trajanje jednog poziva Izvora ili alata
    [string] $Alati = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64"
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2

$T_MS = 200
$R_MS = 100
$U_TOKU = 100
$ISKLJUCEN = 13                  # Potrosac D
$SMIRIVANJE_MS = 3000            # duze od najduzeg roka u ovoj proveri
$CEKANJE_POKRETANJA_S = 60
$CEKANJE_GASENJA_S = 60
$NAJVECI_RAST_HANDLEOVA = 10     # dozvoljen rast samo u drugom opterecenju, manji od broja veza
$PRACENJE_STEKA = 0x1000         # vrednost za +ust u registru
$FUNKCIJA_PROJEKTA = '\bCvor!(main\b|(ServerCvora|VezeDece|UlazneVeze|Potrosaci|StanjeZahteva|' +
    'Veza|SkupSoketa|HashMapa|KruzniBafer|Stablo)::\w)'
$REGISTAR = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\Cvor.exe'
$NAZIVI = @{ 1 = 'Drzava'; 2 = 'Region 1'; 3 = 'Region 2'; 4 = 'Podregion'
    10 = 'Potrosaci A i B'; 12 = 'Potrosaci C i D' }

$osnova = Split-Path -Parent $PSScriptRoot
$programi = Join-Path $osnova "x64\$Verzija"
$cvorExe = Join-Path $programi 'Cvor.exe'
$izvorExe = Join-Path $programi 'Izvor.exe'
$umdhExe = Join-Path $Alati 'umdh.exe'
$gflagsExe = Join-Path $Alati 'gflags.exe'

function PokreniProces([string] $program, [string[]] $argumenti, [string] $ispis) {
    $proces = Start-Process -FilePath $program -ArgumentList $argumenti -NoNewWindow -PassThru `
        -RedirectStandardOutput $ispis -RedirectStandardError "$ispis.greske"
    # Bez uzimanja rucke odmah posle pokretanja izlazni kod kasnije nije dostupan.
    $null = $proces.Handle
    return $proces
}

# Pokrece program, ceka njegov kraj i vraca izlazni kod. Ako traje predugo, ili ako korisnik
# prekine skriptu, program se gasi.
function IzvrsiProgram([string] $program, [string[]] $argumenti, [string] $ispis) {
    $proces = PokreniProces $program $argumenti $ispis
    $sat = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        while (-not $proces.WaitForExit(200)) {
            if ($sat.Elapsed.TotalSeconds -gt $NajduzeSekundi) {
                throw "$(Split-Path -Leaf $program) radi duze od $NajduzeSekundi s i prekinut je"
            }
        }
        return $proces.ExitCode
    } finally {
        if (-not $proces.HasExited) {
            $proces.Kill()
            $proces.WaitForExit()
        }
    }
}

# Pokrece gflags ili umdh. Microsoft ne navodi znacenje njihovih izlaznih kodova, pa se uspeh
# proverava po onome sto je alat napravio, a svaki kod razlicit od 0 ostaje u izvestaju.
function IzvrsiAlat([string] $program, [string[]] $argumenti, [string] $ispis) {
    $kod = IzvrsiProgram $program $argumenti $ispis
    if ($kod -ne 0) {
        $null = $napomene.Add("$(Split-Path -Leaf $program) $($argumenti -join ' ') - izlazni kod $kod")
    }
}

# Vraca true ako je u registru ukljuceno pamcenje mesta svakog zauzimanja memorije za Cvor.exe.
function PamtiSeStek {
    $kljuc = Get-ItemProperty -LiteralPath $REGISTAR -ErrorAction SilentlyContinue
    if ($kljuc -eq $null -or $kljuc.PSObject.Properties['GlobalFlag'] -eq $null) {
        return $false
    }
    $vrednost = $kljuc.GlobalFlag
    if ($vrednost -is [string]) {
        $vrednost = [Convert]::ToInt64($vrednost, $(if ($vrednost -like '0x*') { 16 } else { 10 }))
    }
    return ($vrednost -band $PRACENJE_STEKA) -ne 0
}

# Ukljucuje ili iskljucuje to pamcenje i proverava da li je uspelo.
function PodesiPamcenjeSteka([bool] $ukljuci) {
    $podesavanje = $(if ($ukljuci) { '+ust' } else { '-ust' })
    IzvrsiAlat $gflagsExe @('/i', 'Cvor.exe', $podesavanje) (Join-Path $snimci "gflags$podesavanje.txt")
    if ((PamtiSeStek) -ne $ukljuci) {
        throw "Podesavanje nije promenjeno. Pokrenuti rucno: gflags /i Cvor.exe $podesavanje"
    }
}

function SacekajSpremne($cvorovi) {
    $rok = (Get-Date).AddSeconds($CEKANJE_POKRETANJA_S)
    foreach ($cvor in $cvorovi) {
        while (-not (Select-String -LiteralPath $cvor.Ispis -Pattern 'Cvor je spreman' -Quiet)) {
            if ($cvor.Proces.HasExited -or (Get-Date) -gt $rok) {
                throw "Cvor $($cvor.Id) nije pokrenut. Razlog je u fajlu $($cvor.Ispis)"
            }
            Start-Sleep -Milliseconds 50
        }
    }
}

# Pokrece Izvor vise puta redom. Svaki put se otvara nova veza sa korenom.
function Optereti([string] $naziv, [int] $brojKlijenata) {
    Write-Host "$naziv`: $brojKlijenata veza, po $Zahteva zahteva"
    for ($i = 1; $i -le $brojKlijenata; $i++) {
        $ispis = Join-Path $snimci 'izvor.txt'
        $kod = IzvrsiProgram $izvorExe @("`"$konfiguracija`"", 0, $Zahteva, $U_TOKU,
            '-neodgovoreni', $ISKLJUCEN, $ISKLJUCEN) $ispis
        if ($kod -ne 0) {
            throw "Izvor je javio gresku. Vidi fajl $ispis"
        }
    }
    Start-Sleep -Milliseconds $SMIRIVANJE_MS
}

# Pravi UMDH snimak svakog cvora i pamti broj handle-ova i privatnu memoriju.
function Snimi($cvorovi, [int] $redniBroj) {
    Write-Host "Snimak $redniBroj"
    foreach ($cvor in $cvorovi) {
        $cvor.Proces.Refresh()
        if ($cvor.Proces.HasExited) {
            throw "Cvor $($cvor.Id) je neocekivano zavrsen"
        }
        $cvor.Handleovi += $cvor.Proces.HandleCount
        $cvor.PrivatnaKB += [Math]::Round($cvor.Proces.PrivateMemorySize64 / 1KB)
        $snimak = Join-Path $snimci "$($cvor.Id)-snimak-$redniBroj.txt"
        IzvrsiAlat $umdhExe @("-p:$($cvor.Proces.Id)", "-f:`"$snimak`"") `
            (Join-Path $snimci "$($cvor.Id)-umdh-$redniBroj.txt")
        if (-not (Test-Path -LiteralPath $snimak) -or
            -not (Select-String -LiteralPath $snimak -Pattern 'BackTrace' -Quiet)) {
            throw "UMDH nije napravio ispravan snimak cvora $($cvor.Id). Vidi fajlove u $snimci"
        }
        # BackTrace0 znaci da mesto nije poznato. Ako su svi takvi, poredjenje ne bi imalo smisla.
        if (-not (Select-String -LiteralPath $snimak -Pattern 'BackTrace0*[1-9A-F]' -CaseSensitive -Quiet)) {
            throw 'UMDH ne vidi mesta zauzimanja memorije. To je poznata greska UMDH-a iz SDK-a za ' +
                'Windows 11. Potreban je UMDH iz SDK-a za Windows 10, a njegov folder se zadaje sa -Alati'
        }
    }
}

# Pokrece umdh nad vec napravljenim snimcima i vraca njegov izvestaj.
function Analiziraj([string[]] $snimciZaAnalizu, [string] $izvestaj) {
    $argumenti = @('-d') + @($snimciZaAnalizu | ForEach-Object { "`"$_`"" })
    IzvrsiAlat $umdhExe $argumenti $izvestaj
    Move-Item -LiteralPath "$izvestaj.greske" -Destination $snimci -Force
    return @(Get-Content -LiteralPath $izvestaj)
}

# Poredi dva susedna snimka. Vraca ukupnu razliku i rast svakog mesta, u bajtovima.
function Uporedi($cvor, [int] $prvi) {
    $izvestaj = Join-Path $rezultati "$($cvor.Id)-razlika-$prvi.txt"
    $snimak = Join-Path $snimci "$($cvor.Id)-snimak-"
    $razlika = $null
    $rast = @{}
    # Linija jednog mesta: + razlika ( bajtova posle - bajtova pre ) blokova allocs BackTrace...
    $oblik = '^\s*([+-])\s*(\d+)\s*\(\s*\d+\s*-\s*\d+\s*\)\s*\d+\s+allocs\s+(BackTrace\w+)'
    foreach ($linija in (Analiziraj @("$snimak$prvi.txt", "$snimak$($prvi + 1).txt") $izvestaj)) {
        # Zaglavlje izvestaja je u komentarima i opisuje oblik linija, pa lici na podatke.
        if ($linija -match '^\s*(//|$)') {
            continue
        }
        if ($linija -match $oblik) {
            if ($Matches[1] -eq '+' -and [long] $Matches[2] -gt 0) {
                $rast[$Matches[3]] = [long] $Matches[2]
            }
        } elseif ($linija -match 'BackTrace' -and $linija -match '\ballocs\b') {
            throw "Nepoznat oblik linije u $izvestaj`: $linija"
        } elseif ($linija -match 'Total (increase|decrease)\s*==\s*(-?\d+)') {
            # Novije verzije iza ovoga ispisuju jos i "requested + ... overhead = ...".
            $razlika = [long] $Matches[2]
            if ($Matches[1] -eq 'decrease') {
                $razlika = -[Math]::Abs($razlika)
            }
        }
    }
    if ($razlika -eq $null) {
        throw "U izvestaju nema ukupne razlike: $izvestaj"
    }
    if ($razlika -gt 0 -and $rast.Count -eq 0) {
        throw "Memorija je porasla, ali u izvestaju nema nijednog mesta: $izvestaj"
    }
    return @{ Razlika = $razlika; Rast = $rast }
}

# Proverava da izvestaj sadrzi funkcije ovog projekta. Bez simbola bi pisale samo adrese,
# na primer Cvor!0x00007ff61234abcd.
function ProveriSimbole($cvor) {
    $izvestaj = Join-Path $rezultati "$($cvor.Id)-stanje.txt"
    $linije = Analiziraj @((Join-Path $snimci "$($cvor.Id)-snimak-3.txt")) $izvestaj
    if (@($linije | Where-Object { $_ -cmatch $FUNKCIJA_PROJEKTA }).Count -eq 0) {
        throw "UMDH nije ucitao simbole iz Cvor.pdb, pa mesta nemaju nazive. Vidi $izvestaj"
    }
}

# Vraca true ako vrednost raste i od prvog do drugog i od drugog do treceg snimka.
function RasteObaPuta($vrednosti) {
    return $vrednosti[1] -gt $vrednosti[0] -and $vrednosti[2] -gt $vrednosti[1]
}

# Ocenjuje jedan cvor i vraca njegov red u tabeli.
function Oceni($cvor) {
    ProveriSimbole $cvor
    $prva = Uporedi $cvor 1
    $druga = Uporedi $cvor 2
    $razlozi = @()
    foreach ($mesto in ($druga.Rast.Keys | Sort-Object)) {
        if ($prva.Rast.ContainsKey($mesto)) {
            $razlozi += "$mesto raste oba puta (+$($prva.Rast[$mesto]) B, +$($druga.Rast[$mesto]) B)"
        }
    }
    if ($druga.Razlika -ge $Klijenata * $Zahteva) {
        $razlozi += 'memorija u drugom opterecenju raste bar jedan bajt po zahtevu'
    }
    if ((RasteObaPuta $cvor.Handleovi) -or
        $cvor.Handleovi[2] - $cvor.Handleovi[1] -ge $NAJVECI_RAST_HANDLEOVA) {
        $razlozi += 'broj handle-ova raste'
    }
    if ($cvor.Proces.ExitCode -ne 0) {
        $razlozi += "cvor je zavrsio sa kodom $($cvor.Proces.ExitCode)"
    }
    return New-Object PSObject -Property ([ordered]@{
        'Cvor' = "$($NAZIVI[$cvor.Id]) ($($cvor.Id))"
        'Ishod' = $(if ($razlozi.Count -eq 0) { 'uspesno' } else { 'PROVERITI' })
        'Razlog' = $razlozi -join '; '
        'UMDH razlika 1-2 (B)' = $prva.Razlika
        'UMDH razlika 2-3 (B)' = $druga.Razlika
        'Handle-ova' = $cvor.Handleovi -join ' / '
        'Privatna memorija (KB)' = $cvor.PrivatnaKB -join ' / '
        'Izlazni kod' = $cvor.Proces.ExitCode
    })
}

$administrator = (New-Object Security.Principal.WindowsPrincipal(
    [Security.Principal.WindowsIdentity]::GetCurrent())).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $administrator) {
    Write-Host 'Potrebna su administratorska prava: desni klik na .bat, pa Run as administrator.'
    exit 1
}
$potrebno = @($cvorExe, $izvorExe, (Join-Path $programi 'Cvor.pdb'), $umdhExe, $gflagsExe)
foreach ($program in $potrebno) {
    if (-not (Test-Path -LiteralPath $program)) {
        Write-Host "Nema fajla $program"
        Write-Host "Potrebni su Build Solution ($Verzija) i Debugging Tools for Windows iz Windows SDK-a."
        exit 1
    }
}

$rezultati = Join-Path $osnova ('rezultati\umdh-' + (Get-Date -Format 'yyyy-MM-dd_HH-mm-ss'))
$snimci = Join-Path $rezultati 'snimci'
$null = New-Item -ItemType Directory -Path $snimci

# Nasi simboli su u .pdb fajlovima pored programa, a Windows-ove UMDH sam preuzima.
$kesSimbola = Join-Path $env:TEMP 'ikp_simboli'
$env:_NT_SYMBOL_PATH = "$programi;srv*$kesSimbola*https://msdl.microsoft.com/download/symbols"

$konfiguracija = Join-Path $snimci 'konfiguracija.txt'
$linije = Get-Content -LiteralPath (Join-Path $osnova 'konfiguracija\primer.txt') |
    ForEach-Object { $_ -replace '^T\s.*', "T $T_MS" -replace '^R\s.*', "R $R_MS" }
[System.IO.File]::WriteAllLines($konfiguracija, [string[]] $linije)

$nazivDogadjaja = "IKP_umdh_$PID"
$gasenje = New-Object System.Threading.EventWaitHandle($false,
    [System.Threading.EventResetMode]::ManualReset, $nazivDogadjaja)
$cvorovi = @()
$tabela = @()
$greske = @()
$napomene = New-Object System.Collections.ArrayList
$pamtioSeStek = PamtiSeStek
try {
    if (-not $pamtioSeStek) {
        PodesiPamcenjeSteka $true
    }
    foreach ($id in @(10, 12, 4, 2, 3, 1)) {
        $argumenti = @("`"$konfiguracija`"", $id, '-dogadjaj', $nazivDogadjaja)
        if ($id -eq 12) {
            $argumenti += @('-iskljucen', $ISKLJUCEN)
        }
        $ispis = Join-Path $snimci "cvor-$id.txt"
        $cvorovi += New-Object PSObject -Property @{
            Id = $id; Ispis = $ispis; Proces = (PokreniProces $cvorExe $argumenti $ispis)
            Handleovi = @(); PrivatnaKB = @()
        }
    }
    SacekajSpremne $cvorovi

    Optereti 'Zagrevanje' ([Math]::Max(1, [Math]::Floor($Klijenata / 2)))
    Snimi $cvorovi 1
    Optereti 'Prvo opterecenje' $Klijenata
    Snimi $cvorovi 2
    Optereti 'Drugo opterecenje' $Klijenata
    Snimi $cvorovi 3
} catch {
    $greske += "$_"
} finally {
    $null = $gasenje.Set()
    $rok = (Get-Date).AddSeconds($CEKANJE_GASENJA_S)
    foreach ($cvor in $cvorovi) {
        if (-not $cvor.Proces.WaitForExit([int] [Math]::Max(0, ($rok - (Get-Date)).TotalMilliseconds))) {
            $greske += "Cvor $($cvor.Id) se nije ugasio na vreme i prekinut je"
            $cvor.Proces.Kill()
            $cvor.Proces.WaitForExit()
        }
    }
    $gasenje.Dispose()
    if (-not $pamtioSeStek) {
        try {
            PodesiPamcenjeSteka $false
        } catch {
            $greske += "$_"
        }
    }
}

if ($greske.Count -eq 0) {
    Write-Host 'Poredjenje snimaka. Prvi put moze da potraje, jer se preuzimaju simboli.'
    try {
        foreach ($cvor in ($cvorovi | Sort-Object Id)) {
            $tabela += Oceni $cvor
        }
    } catch {
        $greske += "$_"
    }
}

$uspeh = $greske.Count -eq 0 -and $napomene.Count -eq 0 -and
    @($tabela | Where-Object { $_.Ishod -ne 'uspesno' }).Count -eq 0
$tekst = "Provera curenja, verzija $Verzija`r`n" +
    "Ukupan ishod: $(if ($greske.Count -gt 0) { 'GRESKA' } elseif ($uspeh) { 'uspesno' } else { 'PROVERITI' })`r`n"
foreach ($greska in $greske) {
    $tekst += "Greska: $greska`r`n"
}
foreach ($napomena in $napomene) {
    $tekst += "Napomena: $napomena`r`n"
}
$tekst += "Zahteva izmedju dva susedna snimka: $($Klijenata * $Zahteva), veza: $Klijenata`r`n" +
    "Vrednosti sa / su u snimcima 1, 2 i 3.`r`n"
if ($tabela.Count -gt 0) {
    $tabela | Export-Csv -Path (Join-Path $rezultati 'izvestaj.csv') -NoTypeInformation -Delimiter ';' `
        -Encoding ASCII
    $tekst += $tabela | Format-List | Out-String
}
[System.IO.File]::WriteAllText((Join-Path $rezultati 'izvestaj.txt'), $tekst)
Write-Host ''
Write-Host $tekst
Write-Host "Rezultati su u folderu $rezultati"
exit $(if ($uspeh) { 0 } else { 1 })
