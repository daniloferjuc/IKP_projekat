<#
Stress testovi projekta. Pokrece se preko pokreni_stress.bat.

  Test 1: isti zahtev za celo stablo, posebno za svaki broj potrosaca iz -Potrosaca. Prvo samo
          sa jednim zahtevom u toku, da se vidi cisto kasnjenje kroz stablo, pa sa -UToku zahteva.
  Test 2: -Zahteva zahteva koji redom traze sve delove stabla, sa najvecim brojem potrosaca.
  Test 3: celo stablo sa najvecim brojem potrosaca, od kojih je 10% sporije od roka T. Svaki
          odgovor mora da bude delimican, sa tacnim spiskom tih potrosaca, posle priblizno T.

U svim testovima Izvor za svaki odgovor proverava ukupan zbir i zbir svakog dela, jer je potrosnja
svih potrosaca poznata iz konfiguracije.

Stablo je u svim merenjima isto i ima 4 nivoa: koren, 2 regiona, 10 podregiona i potrosaci. Menja
se samo broj potrosaca, koji su ravnomerno rasporedjeni po podregionima. Potrosaci svakog regiona
rade u jednom procesu, pa se meri 15 procesa Cvor.exe.

Rezultati su u rezultati\<datum i vreme>:
  rezime.txt, rezime.csv     po jedan red za svako merenje
  <merenje>-tok.csv          procesor, memorija i niti tokom merenja
  <merenje>\                 konfiguracija i ispisi svih procesa

U testu 3 "Zakasnelih odgovora" broji odgovore koji su stigli posle roka i zato su ignorisani.
Odgovori na poslednjih nekoliko zahteva se ne broje, jer se stablo gasi pre nego sto stignu.

Ako merenje ne uspe, u rezimeu ostaje njegov red sa ishodom GRESKA i razlogom, a skripta
nastavlja sa sledecim merenjem. Procesor, memorija, niti i promene konteksta odnose se na procese
Cvor.exe. Mreza je zbir bajtova poruka koje su poslali svi cvorovi i Izvor, bez TCP/IP zaglavlja.

Sa opcijom -Profil se umesto ovih testova tri puta ponavlja test 1 sa najvecim brojem potrosaca i
-UToku zahteva u toku. Svaki put profiler iz Visual Studija (CPU Usage) prati drugi proces: koren,
jedan podregion i jedan proces sa potrosacima. Dobijeni fajlovi profil-*.diagsession otvaraju se u
Visual Studiju. Profiler usporava program, pa se ove brojke ne porede sa ostalim merenjima.
#>
[CmdletBinding()]                 # da nepoznata opcija bude greska, a ne da se precuti
param(
    [ValidateSet('Debug', 'Release')] [string] $Verzija = 'Release',
    [int[]] $Potrosaca = @(10, 100, 1000),
    [int] $Zahteva = 10000,         # broj zahteva u testu 2
    [int] $Odgovora = 500000,       # test 1 salje onoliko zahteva da potrosaci daju ovoliko odgovora
    [int] $ZahtevaSporih = 200,     # broj zahteva u testu 3
    [int] $UToku = 10,              # koliko zahteva najvise istovremeno ceka odgovor
    [int] $T = 2000,
    [int] $R = 200,
    [int] $Radnika = 0,             # radnih niti po cvoru; 0 je podrazumevani broj
    [int] $NajduzeSekundi = 600,    # posle ovoga se merenje prekida
    [switch] $Profil,
    [string] $Profiler = ''         # putanja do VSDiagnostics.exe; prazno znaci da se trazi sama
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2

$BROJ_REGIONA = 2
$BROJ_PODREGIONA = 10
$PRVI_PORT = 6000
$PORTOVA_PO_MERENJU = 300         # svako merenje ima svoje portove, da ne smetaju veze prethodnog
$NAJVECI_PORT = 49151             # iznad su portovi koje sistem sam dodeljuje
$PRVI_POTROSAC = 1000
$PERIOD_MERENJA_MS = 500
$VISINA_STABLA = 3                # broj nivoa ispod korena
$KASNJENJE_PREKO_T_MS = 1000      # koliko posle roka T odgovaraju spori potrosaci u testu 3
$TOLERANCIJA_MS = 50              # sistemski sat meri vreme u koracima do 16 ms
$CEKANJE_POKRETANJA_S = 60
$CEKANJE_GASENJA_S = 30
$CEKANJE_PROFILERA_S = 180
$SESIJA_PROFILERA = 21            # bilo koji broj od 1 do 255
$ODGOVORA_ZA_PROFIL = 4           # koliko puta vise odgovora nego u testu 1, da merenje traje duze

$osnova = Split-Path -Parent $PSScriptRoot
$programi = Join-Path $osnova "x64\$Verzija"
$cvorExe = Join-Path $programi 'Cvor.exe'
$izvorExe = Join-Path $programi 'Izvor.exe'

# Vraca prvi pocetni port, od zadatog navise, za koji su slobodni svi portovi jednog merenja.
# Windows ume da rezervise citave opsege portova, na primer za Hyper-V, WSL ili Docker, pa cvor
# tada ne moze da ih koristi iako ih nijedan program ne drzi otvorene.
function NadjiSlobodnePortove([int] $port) {
    $pomeraji = @(0) + (10..(10 + $BROJ_REGIONA - 1)) + (100..(100 + $BROJ_PODREGIONA - 1)) +
        (200..(200 + $BROJ_REGIONA - 1))
    while ($port + $PORTOVA_PO_MERENJU -le $NAJVECI_PORT) {
        $slobodni = $true
        foreach ($pomeraj in $pomeraji) {
            $proba = New-Object System.Net.Sockets.TcpListener([System.Net.IPAddress]::Loopback,
                ($port + $pomeraj))
            $proba.ExclusiveAddressUse = $true
            try {
                $proba.Start()
            } catch {
                $slobodni = $false
                Write-Host "Port $($port + $pomeraj) nije dostupan, pa se prelazi na sledece portove"
                break
            } finally {
                $proba.Stop()
            }
        }
        if ($slobodni) {
            return $port
        }
        $port += $PORTOVA_PO_MERENJU
    }
    throw 'Nema dovoljno slobodnih portova za merenje'
}

# Pise konfiguraciju i vraca ID-jeve cvorova koje treba pokrenuti, od listova ka korenu.
function NapraviKonfiguraciju([string] $putanja, [int] $brojPotrosaca, [int] $port) {
    $linije = @("# Stress test: $brojPotrosaca potrosaca", "T $T", "R $R", '')
    $linije += "cvor 1 0 Drzava 127.0.0.1 $port 0"
    $regioni = @()
    for ($i = 0; $i -lt $BROJ_REGIONA; $i++) {
        $id = 10 + $i
        $regioni += $id
        $linije += "cvor $id 1 Region_$($i + 1) 127.0.0.1 $($port + $id) 0"
    }
    $podregioni = @()
    for ($i = 0; $i -lt $BROJ_PODREGIONA; $i++) {
        $id = 100 + $i
        $podregioni += $id
        $linije += "cvor $id $($regioni[$i % $BROJ_REGIONA]) Podregion_$($i + 1) 127.0.0.1 $($port + $id) 0"
    }
    $procesiPotrosaca = @()
    for ($i = 0; $i -lt $brojPotrosaca; $i++) {
        $id = $PRVI_POTROSAC + $i
        $podregion = $i % $BROJ_PODREGIONA
        $proces = $podregion % $BROJ_REGIONA
        if ($i -lt $BROJ_REGIONA) {
            $procesiPotrosaca += $id
        }
        $linije += "cvor $id $($podregioni[$podregion]) Potrosac_$($i + 1) 127.0.0.1 $($port + 200 + $proces) $(50 + $i % 200)"
    }
    [System.IO.File]::WriteAllLines($putanja, [string[]] $linije)
    return $procesiPotrosaca + $podregioni + $regioni + @(1)
}

# Vraca opcije -kasni za spore potrosace koji rade u procesu cvora $id. Spori su potrosaci sa
# najmanjim ID-jevima, pa su i oni ravnomerno rasporedjeni po podregionima.
function ArgumentiSporih([int] $id, [int] $brojSporih) {
    $argumenti = @()
    for ($spor = $PRVI_POTROSAC; $spor -lt $PRVI_POTROSAC + $brojSporih; $spor++) {
        # Proces je odredjen podregionom, a time i regionom potrosaca.
        if (($spor - $id) % $BROJ_REGIONA -eq 0) {
            $argumenti += @('-kasni', $spor, ($T + $KASNJENJE_PREKO_T_MS))
        }
    }
    return $argumenti
}

function PokreniProces([string] $program, [string[]] $argumenti, [string] $ispis) {
    $proces = Start-Process -FilePath $program -ArgumentList $argumenti -NoNewWindow -PassThru `
        -RedirectStandardOutput $ispis
    # Bez uzimanja rucke odmah posle pokretanja izlazni kod kasnije nije dostupan.
    $null = $proces.Handle
    return $proces
}

# Ceka da svi cvorovi ispisu da su spremni.
function SacekajSpremne($cvorovi) {
    $rok = (Get-Date).AddSeconds($CEKANJE_POKRETANJA_S)
    foreach ($cvor in $cvorovi) {
        while (-not (Select-String -LiteralPath $cvor.Ispis -Pattern 'Cvor je spreman' -Quiet)) {
            if ($cvor.Proces.HasExited -or (Get-Date) -gt $rok) {
                throw "Cvor $($cvor.Id) nije pokrenut. Razlog je u fajlu $($cvor.Ispis)"
            }
            Start-Sleep -Milliseconds 50
        }
        if (Select-String -LiteralPath $cvor.Ispis -Pattern 'nisu uspostavljene' -Quiet) {
            throw "Cvor $($cvor.Id) nije povezan sa svom decom. Vidi fajl $($cvor.Ispis)"
        }
    }
}

# Ukupan broj promena konteksta svih niti zadatih procesa od njihovog pokretanja, ili $null.
# Koristi WMI, jer nazivi brojaca u Get-Counter zavise od jezika sistema.
function PromeneKonteksta($procesi) {
    try {
        $filter = ($procesi | ForEach-Object { "IDProcess=$($_.Id)" }) -join ' OR '
        $niti = @(Get-CimInstance -ClassName Win32_PerfRawData_PerfProc_Thread -Filter $filter)
        if ($niti.Count -eq 0) {
            return $null
        }
        return ($niti | Measure-Object -Property ContextSwitchesPersec -Sum).Sum
    } catch {
        return $null
    }
}

# Trenutno stanje procesa svih cvorova zajedno.
function Stanje($cvorovi) {
    $stanje = @{ ProcesorMs = 0.0; RadnaMB = 0.0; PrivatnaMB = 0.0; Niti = 0 }
    foreach ($cvor in $cvorovi) {
        $proces = $cvor.Proces
        $proces.Refresh()
        if ($proces.HasExited) {
            throw "Cvor $($cvor.Id) je neocekivano zavrsen tokom merenja"
        }
        $stanje.ProcesorMs += $proces.TotalProcessorTime.TotalMilliseconds
        $stanje.RadnaMB += $proces.WorkingSet64 / 1MB
        $stanje.PrivatnaMB += $proces.PrivateMemorySize64 / 1MB
        $stanje.Niti += $proces.Threads.Count
    }
    return $stanje
}

# Vraca ceo sadrzaj fajla. Get-Content cita i fajl koji drugi proces jos drzi otvoren.
function ProcitajIspis([string] $putanja) {
    return [string] (Get-Content -LiteralPath $putanja -Raw)
}

# Vraca broj koji u ispisu stoji posle zadatog teksta.
function ProcitajBroj([string] $ispis, [string] $tekst) {
    if ($ispis -match ([regex]::Escape($tekst) + '\s*([0-9]+(\.[0-9]+)?)')) {
        return [double] $Matches[1]
    }
    throw "U ispisu nema podatka: $tekst"
}

# Brojevi se pisu prema podesavanjima sistema, da bi ih Excel ispravno otvorio.
function Tekst([double] $broj, [int] $decimala = 0) {
    return $broj.ToString("F$decimala")
}

# Vraca putanju do profilera iz najnovijeg instaliranog Visual Studija.
function NadjiProfiler {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        foreach ($instalacija in @(& $vswhere -latest -products * -property installationPath)) {
            $putanja = Join-Path $instalacija 'Team Tools\DiagnosticsHub\Collector\VSDiagnostics.exe'
            if (Test-Path -LiteralPath $putanja) {
                return $putanja
            }
        }
    }
    throw 'Nije pronadjen VSDiagnostics.exe iz Visual Studija. Njegova putanja se zadaje sa -Profiler'
}

# Izvrsava jednu komandu profilera. Njegov ispis ostaje u folderu merenja.
function IzvrsiProfiler([string[]] $argumenti, [string] $ispis) {
    $proces = PokreniProces $Profiler $argumenti $ispis
    if (-not $proces.WaitForExit($CEKANJE_PROFILERA_S * 1000)) {
        $proces.Kill()
        throw "Profiler nije zavrsio za $CEKANJE_PROFILERA_S s. Vidi fajl $ispis"
    }
    if ($proces.ExitCode -ne 0) {
        throw "Profiler je zavrsio sa kodom $($proces.ExitCode). Vidi fajl $ispis"
    }
}

function PokreniProfiler([int] $idProcesa, [string] $folder) {
    $podesavanja = Join-Path (Split-Path -Parent $Profiler) 'AgentConfigs\CpuUsageBase.json'
    IzvrsiProfiler @('start', $SESIJA_PROFILERA, "/attach:$idProcesa", "`"/loadConfig:$podesavanja`"") `
        (Join-Path $folder 'profiler-start.txt')
}

# Zatvara sesiju profilera i pravi .diagsession fajl. Ako ne uspe, sesija je mozda ostala otvorena.
function ZaustaviProfiler([string] $folder, [string] $ispis) {
    IzvrsiProfiler @('stop', $SESIJA_PROFILERA, "`"/output:$folder.diagsession`"") (Join-Path $folder $ispis)
}

# Pokrece i gasi celo stablo. Dok Izvor radi, u $merenje upisuje uzorke i zbirne podatke, pa oni
# ostaju sacuvani i ako funkcija prekine rad zbog greske.
function PokreniMerenje($merenje, [string] $folder, $opis, [int] $port) {
    $konfiguracija = Join-Path $folder 'konfiguracija.txt'
    $idjevi = NapraviKonfiguraciju $konfiguracija $opis.Potrosaca $port

    # Svi cvorovi cekaju isti dogadjaj, pa se gase odjednom i uredno.
    $nazivDogadjaja = "IKP_stress_$PID" + '_' + (Split-Path -Leaf $folder)
    $gasenje = New-Object System.Threading.EventWaitHandle($false,
        [System.Threading.EventResetMode]::ManualReset, $nazivDogadjaja)
    $izvor = $null
    $profilerRadi = $false
    try {
        foreach ($id in $idjevi) {
            $ispis = Join-Path $folder "cvor-$id.txt"
            $argumenti = @("`"$konfiguracija`"", $id, '-dogadjaj', $nazivDogadjaja)
            if ($Radnika -gt 0) {
                $argumenti += @('-radnika', $Radnika)
            }
            if ($id -ge $PRVI_POTROSAC) {
                $argumenti += ArgumentiSporih $id $opis.Sporih
            }
            $merenje.Cvorovi += New-Object PSObject -Property @{
                Id = $id; Ispis = $ispis; Proces = (PokreniProces $cvorExe $argumenti $ispis)
            }
        }
        SacekajSpremne $merenje.Cvorovi
        $procesi = @($merenje.Cvorovi | ForEach-Object { $_.Proces })

        if ($opis.Profilisan -ne 0) {
            $profilisan = $merenje.Cvorovi | Where-Object { $_.Id -eq $opis.Profilisan }
            # Oznaka se postavlja pre pokretanja, jer sesija moze da ostane i ako se pokretanje zaglavi.
            $profilerRadi = $true
            PokreniProfiler $profilisan.Proces.Id $folder
        }

        $kontekstPre = PromeneKonteksta $procesi
        $pre = Stanje $merenje.Cvorovi
        $sat = [System.Diagnostics.Stopwatch]::StartNew()
        $argumenti = @("`"$konfiguracija`"", $opis.Cilj, $opis.Zahteva, $opis.UToku)
        if ($opis.Sporih -gt 0) {
            $argumenti += @('-neodgovoreni', $PRVI_POTROSAC, ($PRVI_POTROSAC + $opis.Sporih - 1))
        }
        $izvor = PokreniProces $izvorExe $argumenti (Join-Path $folder 'izvor.txt')

        $prethodno = $pre
        $prethodnoMs = 0
        do {
            $zavrsen = $izvor.WaitForExit($PERIOD_MERENJA_MS)
            $sada = Stanje $merenje.Cvorovi
            $sadaMs = $sat.ElapsedMilliseconds
            foreach ($polje in @('RadnaMB', 'PrivatnaMB', 'Niti')) {
                $merenje[$polje] = [Math]::Max($merenje[$polje], $sada[$polje])
            }
            $merenje.ProcesorMs = $sada.ProcesorMs - $pre.ProcesorMs
            $merenje.Trajanje = $sadaMs / 1000
            $procesor = 100 * ($sada.ProcesorMs - $prethodno.ProcesorMs) /
                [Math]::Max(1, $sadaMs - $prethodnoMs) / [Environment]::ProcessorCount
            $merenje.Tok += New-Object PSObject -Property ([ordered]@{
                'Vreme (s)' = Tekst ($sadaMs / 1000) 1
                'Procesor (%)' = Tekst $procesor 1
                'Radna memorija (MB)' = Tekst $sada.RadnaMB 1
                'Privatna memorija (MB)' = Tekst $sada.PrivatnaMB 1
                'Niti' = $sada.Niti
            })
            $prethodno = $sada
            $prethodnoMs = $sadaMs
            if (-not $zavrsen -and $sat.Elapsed.TotalSeconds -gt $NajduzeSekundi) {
                throw "Merenje traje duze od $NajduzeSekundi s i prekinuto je"
            }
        } while (-not $zavrsen)
        $kontekstSekundi = $sat.Elapsed.TotalSeconds
        $kontekstPosle = PromeneKonteksta $procesi
        if ($kontekstPre -ne $null -and $kontekstPosle -ne $null) {
            $merenje.Kontekst = Tekst (($kontekstPosle - $kontekstPre) / $kontekstSekundi)
        }
        $merenje.IzlazniKod = $izvor.ExitCode
        if ($profilerRadi) {
            ZaustaviProfiler $folder 'profiler-stop.txt'
            $profilerRadi = $false
            if (-not (Test-Path -LiteralPath "$folder.diagsession")) {
                throw "Profiler nije napravio fajl $folder.diagsession"
            }
        }
    } finally {
        if ($profilerRadi) {
            # Pokretanje, merenje ili zaustavljanje nije uspelo. Pokusava se jos jednom, jer bi otvorena
            # sesija blokirala sledecu sa istim brojem.
            try {
                ZaustaviProfiler $folder 'profiler-stop-ponovo.txt'
            } catch {
                $merenje.OtvorenaSesija = "Sesija profilera mozda nije zatvorena: $_"
            }
        }
        $null = $gasenje.Set()
        $rok = (Get-Date).AddSeconds($CEKANJE_GASENJA_S)
        foreach ($cvor in $merenje.Cvorovi) {
            $ostaloMs = [int] [Math]::Max(0, ($rok - (Get-Date)).TotalMilliseconds)
            if (-not $cvor.Proces.WaitForExit($ostaloMs)) {
                Write-Host "Cvor $($cvor.Id) se nije ugasio na vreme i prekinut je"
                $cvor.Proces.Kill()
                $cvor.Proces.WaitForExit()
            }
        }
        if ($izvor -ne $null -and -not $izvor.HasExited) {
            $izvor.Kill()
            $izvor.WaitForExit()
        }
        $gasenje.Dispose()
    }
}

# Upisuje u red ono sto je ispisao Izvor. Vraca razlog neuspeha, ili prazan tekst.
function ObradiIspisIzvora($red, [string] $ispis, [int] $izlazniKod, $opis) {
    $brojZahteva = $opis.Zahteva
    $poslato = ProcitajBroj $ispis 'Poslato zahteva:'
    $primljeno = ProcitajBroj $ispis 'primljeno odgovora:'
    $potpunih = ProcitajBroj $ispis 'Potpunih:'
    $delimicnih = ProcitajBroj $ispis 'delimicnih:'
    $nepoznatih = ProcitajBroj $ispis 'nepoznat cilj:'
    $pogresnih = ProcitajBroj $ispis 'Pogresan zbir:'
    $red['Poslato'] = Tekst $poslato
    $red['Primljeno'] = Tekst $primljeno
    $red['Potpunih'] = Tekst $potpunih
    $red['Delimicnih'] = Tekst $delimicnih
    $red['Nepoznat cilj'] = Tekst $nepoznatih
    $red['Pogresan zbir'] = Tekst $pogresnih
    $pogresnihSpiskova = ProcitajBroj $ispis 'pogresan spisak neodgovorenih:'
    $red['Pogresan spisak'] = Tekst $pogresnihSpiskova
    if ($primljeno -gt 0) {
        $red['Odgovora u sekundi'] = Tekst ($primljeno / [Math]::Max(0.001, (ProcitajBroj $ispis 'Ukupno vreme:')))
        $najkrace = ProcitajBroj $ispis 'najkrace'
        $p95 = ProcitajBroj $ispis 'p95'
        $red['Najkrace (ms)'] = Tekst $najkrace 2
        $red['Prosecno (ms)'] = Tekst (ProcitajBroj $ispis 'prosecno') 2
        $red['p95 (ms)'] = Tekst $p95 2
        $red['Najduze (ms)'] = Tekst (ProcitajBroj $ispis 'najduze') 2
    }

    # Svaki zahtev mora da dobije potpun ili delimican odgovor, jer svi trazeni delovi postoje.
    if ($poslato -ne $brojZahteva -or $primljeno -ne $brojZahteva) {
        return "Od $brojZahteva zahteva poslato je $poslato, a odgovora je primljeno $primljeno"
    }
    if ($nepoznatih -ne 0 -or $potpunih + $delimicnih -ne $brojZahteva) {
        return "Za $nepoznatih zahteva koren je javio da trazeni deo ne postoji"
    }
    if ($pogresnih -ne 0) {
        return "Pogresan zbir u $pogresnih odgovora"
    }
    if ($opis.Sporih -gt 0) {
        if ($pogresnihSpiskova -ne 0 -or $delimicnih -ne $brojZahteva) {
            return "Spisak neodgovorenih nije tacan u $pogresnihSpiskova odgovora, a delimicnih je $delimicnih"
        }
        # Roditelj ceka spore potrosace T, a svaki nivo iznad njega ima jos R za prenos i obradu.
        $najkasnije = $T + $VISINA_STABLA * $R
        if ($najkrace -lt $T - $TOLERANCIJA_MS -or $p95 -gt $najkasnije) {
            return "Vreme odziva nije priblizno T: najkrace $najkrace ms, p95 $p95 ms"
        }
    }
    if ($izlazniKod -ne 0) {
        return "Izvor je zavrsio sa kodom $izlazniKod"
    }
    return ''
}

# Izvrsava jedno merenje i vraca njegov red za rezime, i kada merenje ne uspe.
function Izmeri([string] $naziv, $opis, [int] $port) {
    Write-Host ''
    Write-Host "$naziv ($($opis.Potrosaca) potrosaca, $($opis.Zahteva) zahteva, najvise u toku: $($opis.UToku))"
    $red = [ordered]@{ 'Merenje' = $naziv; 'Ishod' = 'GRESKA'; 'Razlog' = '' }
    $red['Potrosaca'] = $opis.Potrosaca
    $red['Sporih'] = $opis.Sporih
    $red['Zahteva'] = $opis.Zahteva
    $red['U toku'] = $opis.UToku
    foreach ($kolona in @('Poslato', 'Primljeno', 'Potpunih', 'Delimicnih', 'Nepoznat cilj',
            'Pogresan zbir', 'Pogresan spisak', 'Odgovora u sekundi', 'Najkrace (ms)',
            'Prosecno (ms)', 'p95 (ms)', 'Najduze (ms)', 'Trajanje (s)', 'Procesor (%)', 'Radna memorija (MB)', 'Privatna memorija (MB)', 'Mreza (MB)',
            'Mreza (MB/s)', 'Niti', 'Promena konteksta u sekundi', 'Zakasnelih odgovora',
            'Neispravno ugasenih')) {
        $red[$kolona] = ''
    }
    $merenje = @{
        Cvorovi = @(); Tok = @(); RadnaMB = 0.0; PrivatnaMB = 0.0; Niti = 0; ProcesorMs = 0.0
        Trajanje = 0.0; Kontekst = 'nedostupno'; IzlazniKod = 0; OtvorenaSesija = ''
    }
    $folder = Join-Path $rezultati $naziv
    $ispisIzvora = ''
    try {
        $null = New-Item -ItemType Directory -Path $folder
        PokreniMerenje $merenje $folder $opis $port
        $ispisIzvora = ProcitajIspis (Join-Path $folder 'izvor.txt')
        Write-Host $ispisIzvora.TrimEnd()
        $red['Razlog'] = ObradiIspisIzvora $red $ispisIzvora $merenje.IzlazniKod $opis
    } catch {
        $red['Razlog'] = "$_"
    }
    if ($merenje.OtvorenaSesija -ne '') {
        $red['Razlog'] = "$($red['Razlog']). $($merenje.OtvorenaSesija)"
        $script:profilerBlokiran = $true
    }

    $poslatoBajtova = 0.0
    $zakasnelih = 0.0
    $neispravnoUgasenih = 0
    foreach ($cvor in $merenje.Cvorovi) {
        $ispisCvora = ProcitajIspis $cvor.Ispis
        if ($cvor.Proces.ExitCode -ne 0 -or $ispisCvora -notmatch 'Poslato bajtova') {
            $neispravnoUgasenih++
        } else {
            $poslatoBajtova += ProcitajBroj $ispisCvora 'Poslato bajtova:'
            $zakasnelih += ProcitajBroj $ispisCvora 'Ignorisanih zakasnelih odgovora:'
        }
    }
    $red['Zakasnelih odgovora'] = Tekst $zakasnelih
    $red['Neispravno ugasenih'] = $neispravnoUgasenih
    if ($red['Razlog'] -eq '' -and $neispravnoUgasenih -gt 0) {
        $red['Razlog'] = "Nije se uredno ugasilo $neispravnoUgasenih cvorova"
    }

    if ($merenje.Tok.Count -gt 0) {
        $merenje.Tok | Export-Csv -Path "$folder-tok.csv" -NoTypeInformation -Delimiter ';' -Encoding ASCII
        $trajanje = [Math]::Max(0.001, $merenje.Trajanje)
        $red['Trajanje (s)'] = Tekst $trajanje 2
        $red['Procesor (%)'] = Tekst ($merenje.ProcesorMs / 10 / $trajanje / [Environment]::ProcessorCount) 1
        $red['Radna memorija (MB)'] = Tekst $merenje.RadnaMB 1
        $red['Privatna memorija (MB)'] = Tekst $merenje.PrivatnaMB 1
        $red['Niti'] = $merenje.Niti
        $red['Promena konteksta u sekundi'] = $merenje.Kontekst
        # Bez podataka svih procesa zbir ne bi bio tacan, pa polje tada ostaje prazno.
        if ($neispravnoUgasenih -eq 0 -and $ispisIzvora -match 'Poslato bajtova') {
            $poslatoBajtova += ProcitajBroj $ispisIzvora 'Poslato bajtova:'
            $red['Mreza (MB)'] = Tekst ($poslatoBajtova / 1MB) 2
            $red['Mreza (MB/s)'] = Tekst ($poslatoBajtova / 1MB / $trajanje) 2
        }
    }

    if ($red['Razlog'] -ne '') {
        Write-Host "Greska: $($red['Razlog'])"
    } elseif ($opis.Sporih -eq 0 -and (ProcitajBroj $ispisIzvora 'delimicnih:') -gt 0) {
        $red['Ishod'] = 'ima delimicnih'
    } else {
        $red['Ishod'] = 'uspesno'
    }
    return New-Object PSObject -Property $red
}

# Pise rezime svih dosadasnjih merenja. Poziva se posle svakog, da rezultati ostanu i posle prekida.
function SacuvajRezime($rezime) {
    $rezime | Export-Csv -Path (Join-Path $rezultati 'rezime.csv') -NoTypeInformation -Delimiter ';' `
        -Encoding ASCII
    $tekst = "Verzija: $Verzija, zahteva u toku: $UToku, T = $T ms, R = $R ms, " +
        "logickih procesora: $([Environment]::ProcessorCount)`r`n" +
        "Cvorova po nivou: 1 koren, $BROJ_REGIONA regiona, $BROJ_PODREGIONA podregiona i potrosaci`r`n" +
        ($rezime | Format-List | Out-String)
    [System.IO.File]::WriteAllText((Join-Path $rezultati 'rezime.txt'), $tekst)
}

if (-not (Test-Path $cvorExe) -or -not (Test-Path $izvorExe)) {
    Write-Host "Nema programa u $programi. Prvo uraditi Build Solution ($Verzija)."
    exit 1
}
foreach ($broj in $Potrosaca) {
    if ($broj -lt $BROJ_PODREGIONA) {
        Write-Host "Potrebno je najmanje $BROJ_PODREGIONA potrosaca, po jedan za svaki podregion."
        exit 1
    }
}

if ($Profil -and $Profiler -eq '') {
    $Profiler = NadjiProfiler
}

$rezultati = Join-Path $osnova ('rezultati\' + (Get-Date -Format 'yyyy-MM-dd_HH-mm-ss'))
$null = New-Item -ItemType Directory -Path $rezultati
# Cilj 1 je celo stablo. Uz cilj 0 Izvor redom trazi sve delove.
$merenja = @()
$najveci = ($Potrosaca | Measure-Object -Maximum).Maximum
if ($Profil) {
    $brojZahteva = [int] [Math]::Max(1, [Math]::Floor($ODGOVORA_ZA_PROFIL * $Odgovora / $najveci))
    foreach ($praceni in @(@('koren', 1), @('podregion', 100), @('potrosaci', $PRVI_POTROSAC))) {
        $merenja += @{
            Naziv = "profil-$($praceni[0])"; Potrosaca = $najveci; Sporih = 0; Cilj = 1
            Zahteva = $brojZahteva; UToku = $UToku; Profilisan = $praceni[1]
        }
    }
} else {
    foreach ($broj in $Potrosaca) {
        $brojZahteva = [int] [Math]::Max(1, [Math]::Floor($Odgovora / $broj))
        foreach ($najviseUToku in @(@(1, $UToku) | Select-Object -Unique)) {
            $merenja += @{
                Naziv = "test1-$broj-utoku$najviseUToku"; Potrosaca = $broj; Sporih = 0; Cilj = 1
                Zahteva = $brojZahteva; UToku = $najviseUToku; Profilisan = 0
            }
        }
    }
    $merenja += @{
        Naziv = 'test2'; Potrosaca = $najveci; Sporih = 0; Cilj = 0; Zahteva = $Zahteva; UToku = $UToku
        Profilisan = 0
    }
    $merenja += @{
        Naziv = 'test3-spori'; Potrosaca = $najveci; Sporih = [int] [Math]::Floor($najveci / 10); Cilj = 1
        Zahteva = $ZahtevaSporih; UToku = $UToku; Profilisan = 0
    }
}

$profilerBlokiran = $false        # sledece profilisanje sa istim brojem sesije ne bi uspelo
$rezime = @()
$port = $PRVI_PORT
foreach ($opis in $merenja) {
    $port = NadjiSlobodnePortove $port
    $rezime += Izmeri $opis.Naziv $opis $port
    SacuvajRezime $rezime
    if ($profilerBlokiran) {
        Write-Host ''
        Write-Host 'Preostala profilisanja su preskocena. Pre novog pokusaja zatvoriti sesiju komandom:'
        Write-Host "& '$Profiler' stop $SESIJA_PROFILERA '/output:$rezultati\prekinuto.diagsession'"
        break
    }
    $port += $PORTOVA_PO_MERENJU
}

Write-Host ''
Write-Host (Get-Content -LiteralPath (Join-Path $rezultati 'rezime.txt') -Raw)
Write-Host "Rezultati su u folderu $rezultati"
$neuspelih = @($rezime | Where-Object { $_.Ishod -eq 'GRESKA' }).Count
if ($neuspelih -gt 0) {
    Write-Host "Neuspelih merenja: $neuspelih"
    exit 1
}
exit 0
