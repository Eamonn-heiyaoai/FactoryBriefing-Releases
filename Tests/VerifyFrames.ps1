# SPDX-License-Identifier: MPL-2.0
param([Parameter(Mandatory)][string]$Run,[switch]$Restore)
$ErrorActionPreference='Stop'
$root=Join-Path $PSScriptRoot '..\WorldTest23'
$prefix=if($Restore){'FB251B'}else{'FB251A'}
$frames=Join-Path $root 'Saved\Screenshots\Windows'
Add-Type -AssemblyName System.Drawing
function Measure-BriefFrame([string]$name) {
 $b=[System.Drawing.Bitmap]::new($name)
 try{
  $bar=@('ff333b43','ffdcdfe1')
  $base=@('ff252b31','ffedeef0')
  $x=[int]($b.Width*0.22)
  $y=0;while($y -lt $b.Height -and $b.GetPixel($x,$y).Name -notin $bar){$y++}
  if($y -gt $b.Height/3){ throw "No header in $name" }
  $l=$x;$r=$x
  while($l -gt 0 -and $b.GetPixel($l-1,$y+3).Name -in $bar){$l--}
  while($r+1 -lt $b.Width -and $b.GetPixel($r+1,$y+3).Name -in $bar){$r++}
  $bottom=$b.Height-1
  while($bottom -gt $y -and $b.GetPixel($l+3,$bottom).Name -notin $base){$bottom--}
  $h=$y;while($h -lt $bottom -and $b.GetPixel($l+3,$h).Name -in $bar){$h++}
  $row=$h;while($row -lt $bottom -and $b.GetPixel([int]($b.Width*.18),$row).Name -notin @('ff181e23','ff24272a')){$row++}
  if($row -ge $bottom -or $r-$l -lt $b.Width*0.6){throw "Missing first row or panel in $name"}
  # Sample the logo, title, search box, toolbar and column headings.
  # Exclude the timer and the changing figures of the simulation.
  $points=[System.Collections.Generic.List[int]]::new()
  for($j=$y+3;$j -lt $row-1;$j+=4){
   $limit=if($j -gt $h){0.55}else{0.79}
   for($i=$l+3;$i -lt $l+($r-$l)*$limit;$i+=5){$points.Add($b.GetPixel($i,$j).ToArgb())}
  }
  $bytes=New-Object byte[] ($points.Count*4)
  [Buffer]::BlockCopy($points.ToArray(),0,$bytes,0,$bytes.Length)
  $stamp=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).Substring(0,16)
  "$($b.Width)x$($b.Height) panel=$($r-$l+1)x$($bottom-$y+1) origin=$l,$y toolbar=$h firstRow=$row header=$stamp"
 }finally{$b.Dispose()}
}

$lines=Get-Content -LiteralPath (Join-Path $root "$Run.log")
$icons=@($lines -match 'DeviceIcons live=')
if(!$icons.Count -or $icons.Count -ne @($lines -match 'DeviceSum side=').Count){throw 'Incomplete icon records'}
foreach($line in $icons){
 if($line -notmatch 'DeviceIcons live=(\d+) icons=(\d+)' -or $Matches[1] -ne $Matches[2]){throw "Missing device icon $line"}
}
$geometry=foreach($step in 95,96,98,109,114){
 foreach($frame in 0..4){
   $path=Join-Path $frames ("${prefix}Frame${step}_$frame.png")
   if((Get-Item $path).LastWriteTime -lt (Get-Item "$root\$Run.log").CreationTime.AddSeconds(-2)){throw "Stale frame $path"}
   Measure-BriefFrame $path
 }
}
$groups=@($geometry|Group-Object)
if($groups.Count -ne 1){$groups | ForEach-Object {"$($_.Count) $($_.Name)"};throw "Frame mismatch in $Run"}
"PASS $Run 25 consecutive switch frames in 5 sequences, $($groups[0].Name). All observed device icons present."
