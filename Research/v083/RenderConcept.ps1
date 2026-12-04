param([Parameter(Mandatory)][string]$Frames, [Parameter(Mandatory)][string]$Output)
$ErrorActionPreference = 'Stop'
$data = [object[]]::new(6)
for ($family=0; $family -lt 6; $family++) {
    $data[$family] = [object[]]::new(17)
    for ($frame=0; $frame -lt 17; $frame++) { $data[$family][$frame] = [double[]]::new(161) }
}
foreach ($line in Get-Content -LiteralPath $Frames) {
    $row = $line.Split(',')
    $data[[int]$row[0]][[int]$row[1]][[int]$row[2]] = [double]::Parse($row[3], [Globalization.CultureInfo]::InvariantCulture)
}
$template = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'WavetableConcept.html'))
[IO.File]::WriteAllText($Output, $template.Replace('__FRAMES__', (ConvertTo-Json -Compress -Depth 5 -InputObject $data)))
