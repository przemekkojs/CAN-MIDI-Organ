# Kompiluje trzy role x SERIAL_DEBUG 0/1 i wypisuje rozmiary. Uruchom z katalogu repozytorium.
$cli = "D:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
$root = Split-Path -Parent $PSScriptRoot
$sketch = Join-Path $root "CAN-MIDI-Organ-Test"
$roles = @{ 77 = 'M'; 76 = 'L'; 80 = 'P' }
foreach ($m in 77, 76, 80) {
    foreach ($d in 0, 1) {
        $flags = "-DMODE=$m -DSERIAL_DEBUG=$d"
        $out = & $cli compile --fqbn arduino:avr:nano:cpu=atmega328 --build-property "compiler.cpp.extra_flags=$flags" $sketch 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0) { Write-Host $out; Write-Host "BLAD: rola $($roles[$m]) SERIAL_DEBUG=$d"; exit 1 }
        $flash = if ($out -match '(?:Sketch uses|Szkic u\S+) (\d+) ') { $Matches[1] } else { '?' }
        $ram = if ($out -match '(?:Global variables use|Zmienne globalne u\S+) (\d+) ') { $Matches[1] } else { '?' }
        "{0} dbg={1} flash={2} ram={3}" -f $roles[$m], $d, $flash, $ram
    }
}

# Moduł MIDI: transport UART i USB (MIDIUSB) tylko na MCU z natywnym USB / drugim UART-em
foreach ($t in 1, 2) {
    $flags = "-DMODE=77 -DMIDI_TRANSPORT=$t"
    $out = & $cli compile --fqbn arduino:avr:leonardo --build-property "compiler.cpp.extra_flags=$flags" $sketch 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0) { Write-Host $out; Write-Host "BLAD: Leonardo MIDI_TRANSPORT=$t"; exit 1 }
    $flash = if ($out -match '(?:Sketch uses|Szkic u\S+) (\d+) ') { $Matches[1] } else { '?' }
    "Leonardo M midi=$t flash=$flash"
}
