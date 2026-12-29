# SPDX-License-Identifier: MPL-2.0
param([Parameter(Mandatory)][string]$Run,[switch]$Restore)
$ErrorActionPreference='Stop'
$lines=Get-Content -LiteralPath (Join-Path $PSScriptRoot "..\WorldTest23\$Run.log")
$steps=@($lines -match 'QA2 step=')
$pointers=@($lines -match 'Pointer id=')
$pages=0,0,1,1,0,1,0,2,1,2,0,0,0,0,0,0,0,0,0,0,0,0,11,11,0,0,0
$pages+=@(0,0,0,0,0,0,0,0)
$pages+=@(0)*92
$problems=@()
$details=@($lines -match 'QA22 step=')
if ($details.Count -ne 127){$problems+='Missing search state'}
if (!($lines -match 'Stock ready: boxes=107 tanks=26 depots=1 distinct=\d+ missing=0')){$problems+='Storage scan failed'}
$stocks=@($lines -match 'LogFactoryBriefing: Display: Stock\|')
if($stocks.Count -ne 105){$problems+='Stock rows'}
if(!($stocks -match 'Stock\|原油\|[1-9]') -or !($stocks -match 'Stock\|塑料\|[1-9]')){$problems+='Missing liquid or solid'}

if($steps.Count -ne 127){$problems+="States: $($steps.Count)"}
for($i=0;$i -lt $steps.Count;$i++){
    $open=[int]($i -notin @(0,14,18,20,31,126))
    $filter=[int]($i -in @(11,12))
    $light=[int](($i -ge 16) -xor $Restore.IsPresent)
    $range=if($i -eq 106){60}elseif($i -in 26,27,54,107){300}elseif($i -in 28,55,108){900}elseif($i -in (29..32) -or $i -ge 56){3600}else{60}
    $pins=if($Restore){[int]($i -lt 46)}else{[int]($i -ge 37)}
    $fav=[int]($i -in (40..46))
    if($details[$i] -notmatch "QA22 step=$i only=$fav pins=$pins "){$problems+=$details[$i]}
    if($i -in 35,36,37 -and $details[$i] -notmatch 'rows=7 pinned=\d name=.*铁.* query=铁$'){$problems+=$details[$i]}
    if($i -in 38,39 -and $details[$i] -notmatch 'rows=105 pinned=1 name=.*铁.* query=$'){$problems+=$details[$i]}
    if($i -in 40,41,44,45 -and $details[$i] -notmatch 'rows=1 pinned=1 name=.*铁.* query=$'){$problems+=$details[$i]}
    if($i -in 42,43 -and $details[$i] -notmatch 'rows=0 pinned=0 name= query=ZZX$'){$problems+=$details[$i]}
    if($Restore -and $i -eq 1 -and $details[$i] -notmatch 'pinned=1 name=.*铁.* query=$'){$problems+='Pin restore'}
    if($Restore -and $i -eq 46 -and $details[$i] -notmatch 'rows=0 pinned=0'){$problems+='Unpin'}
    $expect="step=$i t=\d+ open=$open page=$($pages[$i]) filter=$filter light=$light cursor=$open move=$open look=$open ignored=$open focus=$open range=$range$"
    if ($steps[$i] -notmatch $expect){$problems+=$steps[$i]}
}
if ($pointers.Count -ne 69 -or ($pointers -match 'hit=0')){$problems+="Pointer actions: $($pointers.Count), misses: $(@($pointers -match 'hit=0').Count)"}
if(!($lines -match 'LogExit: Exiting') -or ($lines -match 'Fatal error|LogWindows: Error|Ensure condition failed|unavailable event|LogFactoryBriefing: (Error|Warning)')){$problems+='Runtime failure'}
if(!($lines -match 'Report ready: 105 items, 347 machines, 0 pending inventory bindings')){$problems+='Missing equipment'}
$values=@($lines -match 'LogFactoryBriefing: Display: QA\|')
if($values.Count -ne 105){$problems+="Rate count: $($values.Count)"}
$extra=@($lines -match 'QA23 step=')
if ($extra.Count -ne 79){$problems+='Missing new states'}
foreach($s in $extra){
  if ($s -notmatch 'QA23 step=(\d+) name=(.*?) depth=(\d+) forecast=(\d+) prediction=(.*?) range=(\d+) rows=(\d+)'){ $problems+=$s; continue }
  $k=[int]$Matches[1];$item=$Matches[2];$depth=[int]$Matches[3];$option=[int]$Matches[4];$prediction=$Matches[5]
  $on=[int](($k -lt 52) -xor $Restore.IsPresent)
  if ($option -ne $on -or (!$on -and $prediction) -or ($item -and $on -and !$prediction)){$problems+=$s}
  if ($k -in (50..57) -or $k -in 60,61,62,65){if($item -ne '铁锭' -or $depth -ne 0){$problems+=$s}}
  if ($k -in 58,59,63,64 -and ($depth -ne 1 -or !$item -or $item -eq '铁锭')){$problems+=$s}
  if ($k -in 71,72 -and $item -ne '原油'){$problems+=$s}
}
if ($details[66] -notmatch 'rows=1 pinned=\d name=铁锭 query=铁锭'){$problems+='Failed to restore search'}
$balances=@($lines -match 'Balance item=')
if($balances.Count -lt 10 -or @($balances -notmatch 'error=0\.000000$').Count){$problems+='Incorrect route totals'}
foreach($span in 60,300,900,3600){
 if(!($balances -match "item=铁锭 range=$span sources=[1-9]\d* uses=[1-9]")){$problems+="Missing iron routes $span"}
}
if ($lines -match 'No control |Stock cross-check: .*mismatches=[1-9]'){$problems+='Missed click or stock mismatch'}
$cards=@($lines -match 'Cards step=')
if ($cards.Count -ne 76){$problems+='Missing recipe card state'}
foreach($entry in $cards){
    if($entry -notmatch 'Cards step=(\d+) made=(\d) used=(\d) fourth=(\d) extra=(\d) missing=(\d+)'){$problems+=$entry; continue}
    $k=[int]$Matches[1]
    $left=[int]($k -in 61,62,65,87,88,89 -or $k -in (97..114))
    $right=[int]($k -in 57,60,61,62,65,72,73,74,75,78,81,88,89,90,91)
    if($Matches[2] -ne "$left" -or $Matches[3] -ne "$right" -or $Matches[6] -ne '0'){$problems+=$entry}
    if($k -in 72,73,78,81 -and $Matches[5] -ne 1){$problems+='Missing byproduct'}
    if($k -in 87,88,89 -and $Matches[4] -ne 1){$problems+='Missing fourth ingredient'}
}
if(!($extra -match 'step=79 name=聚合树脂 depth=1') -or !($extra -match 'step=81 name=原油 depth=0') -or !($extra -match 'step=88 name=重型模块化框架 depth=0')){$problems+='Card navigation'}
$units=@($lines -match 'Units step=')
if($units.Count -ne 34){$problems+='Missing equipment state'}
foreach($entry in $units){
 if($entry -notmatch 'Units step=(\d+) open=(\d+) count=(\d+) page=(\d+) card=(\d+) name=(.*)'){$problems+=$entry;continue}
 $k=[int]$Matches[1]; $count=0
 if($k -in (99..109)){$count=14}elseif($k -in 112,113){$count=6}elseif($k -in 120,121){$count=4}elseif($k -in 123,124){$count=8}
 $page=[int]($k -in 101,102,104)
 if([int]$Matches[2] -ne [int]($count -gt 0) -or [int]$Matches[3] -ne $count -or [int]$Matches[4] -ne $page){$problems+=$entry}
 if($k -in (97..114) -and ($Matches[5] -ne '1' -or $Matches[6] -ne '铁锭')){$problems+=$entry}
 if($k -in (119..124) -and $Matches[6] -ne '原油'){$problems+=$entry}
}
$deviceSums=@($lines -match 'DeviceSum side=')
foreach($s in $deviceSums){
 if($s -notmatch 'count=(\d+) live=(\d+) running=(\d+) indicators=(\d+) missing=0 .*error=0\.0000000$'){$problems+=$s;continue}
 if($Matches[1] -ne $Matches[2] -or $Matches[2] -ne $Matches[4]){$problems+=$s}
}
foreach($span in 60,300,900,3600){
 if(!($deviceSums -match "side=made range=$span count=14 ")){$problems+="Missing device window $span"}
}
if(!($deviceSums -match 'side=used .*count=6 ') -or !($deviceSums -match 'side=made .*count=4 ') -or !($deviceSums -match 'side=used .*count=8 ')){$problems+='Missing consumer, extractor or fluid check'}
if ($problems.Count -gt 0){$problems; throw "$($problems.Count) failures in $Run"}
"PASS $Run 127 states, 4 history ranges, 69 pointer events, 105 rate rows, inline cards, byproduct navigation, equipment states and page navigation, exact machine totals, normal exit."
