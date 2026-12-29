# SPDX-License-Identifier: MPL-2.0
param([Parameter(Mandatory)][string]$Run)
$ErrorActionPreference='Stop'
$lines=Get-Content -LiteralPath (Join-Path $PSScriptRoot "..\WorldTest23\$Run.log")
if($lines -match 'Fatal error|Ensure condition failed|No control |hit=0|Locator unavailable' -or !($lines -match 'LogExit: Exiting')){throw "Incomplete test $Run"}
function Get-LocatorState([int]$step) {
 $state=@($lines -match "MapQA step=$step ")
 if($state.Count -ne 1 -or $state[0] -notmatch 'id=(\d+) unlocked=1 page=1 route=(\S+) '){throw "Wrong route or page at $step"}
 [pscustomobject]@{ID=[int]$Matches[1];Route=$Matches[2]}
}
$first=Get-LocatorState 8
$second=Get-LocatorState 10
$third=Get-LocatorState 22
if(!$first.ID -or !$second.ID -or !$third.ID -or @(@($first.ID,$second.ID,$third.ID)|Sort-Object -Unique).Count -ne 3){throw 'Failed to switch targets'}
if($first.Route -ne $third.Route -or (Get-LocatorState 11).ID -or (Get-LocatorState 24).ID){throw 'Failed to resume or clear'}
$events=@($lines -match 'Locator (before|added|removed) id=')
$counts=@()
if($events.Count -ne 9){throw "Registration count $($events.Count)"}
for($i=0;$i -lt 9;++$i){
 $id=@($first.ID,$second.ID,$third.ID)[[math]::Floor($i/3)]
 $kind=@('before','added','removed')[$i%3]
 $number=[int](($i%3) -eq 1)
 if($events[$i] -notmatch "Locator $kind id=$id compass=$number (pins=\d+ all=\d+ replicated=\d+) "){throw $events[$i]}
 $counts+=$Matches[1]
}
if(@($counts|Sort-Object -Unique).Count -ne 1){throw 'Changed permanent markers or replication arrays'}
if(!($lines -match 'Locator center=1 zoom=[4-8]\.') -or !($lines -match 'QA2 step=20 .*open=0 .*cursor=0 move=0 look=0 ignored=0') -or !($lines -match 'QA2 step=22 .*open=1 .*focus=1') -or !($lines -match 'QA2 step=25 .*open=0 .*cursor=0 move=0 look=0 ignored=0')){throw 'Focus or map failed'}
if(@($lines -match 'Locator brush .* new=Icon').Count -ne 3){throw 'No native icon brush'}
$before=($lines -match 'QA2 step=16 ')[0]
$view=@($lines[0..([array]::IndexOf($lines,$before))] -match 'Locator screen=.*zoom=[4-8]\.')
if(!$view.Count -or $view[-1] -notmatch 'screen=([\d.-]+),([\d.-]+) viewport=(\d+)x(\d+)'){throw 'Missing location geometry'}
$x=[double]$Matches[1]/[int]$Matches[3]
$y=[double]$Matches[2]/[int]$Matches[4]
if([math]::Abs($x-.5) -gt .05 -or [math]::Abs($y-.5) -gt .05){throw "Off center $x $y"}
"PASS $Run targets $($first.ID),$($second.ID),$($third.ID), page 2, map + compass, switch, cancel, focus restored, unchanged $($counts[0]); center $x $y"
