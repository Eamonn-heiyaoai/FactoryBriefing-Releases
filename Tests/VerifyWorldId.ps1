# SPDX-License-Identifier: MPL-2.0
param([string]$Directory=(Join-Path $PSScriptRoot '..\WorldIdChecks'))
$ErrorActionPreference='Stop'
$scopes=@()
$labels=@()
$selected=@()
foreach($n in 1,2,3){
    $lines=Get-Content -LiteralPath "$Directory\World$n.log"
    $initial=[int]($n -eq 3)
    $info=@($lines -match 'Pin scope=')
    if($info.Count -ne 1 -or $info[0] -notmatch "Pin scope=([A-F0-9]{40}) loaded=$initial label=(.+)$"){throw "Wrong ID or load count in test $n"}
    $scopes+=$Matches[1]
    $labels+=$Matches[2]
    if(!($lines -match "QA22 step=1 only=0 pins=$initial rows=[1-9]\d* pinned=$initial ") -or !($lines -match 'QA22 step=3 only=1 pins=1 rows=1 pinned=1 ')){throw "Unexpected pins in test $n"}
    if(!($lines -match 'LogExit: Exiting') -or ($lines -match 'Fatal error|Ensure condition failed|LogFactoryBriefing: (Error|Warning)|hit=0')){throw "Runtime error in test $n"}
    $item=(($lines -match 'QA22 step=3 ') -replace '.* name=','') -replace ' query=.*',''
    $selected+=$item
    "PASS test $n label=$($labels[-1]) initial=$initial selected=$item"
}
if ($labels[0] -cne $labels[1] -or $labels[0] -ceq $labels[2]){throw 'Did not exercise same name and rename'}
if ($scopes[0] -ne $scopes[2] -or $scopes[0] -eq $scopes[1]){throw 'Save identifier mismatch'}
if ($selected[0] -ne $selected[2] -or $selected[0] -eq $selected[1]){throw 'Cross-world leak'}
$dir=Join-Path $Directory 'Saved\Config\FactoryBriefing\FavoritesById'
if (@(Get-ChildItem $dir -Filter '*.txt').Count -ne 2){throw 'Unexpected number of ID files'}
if ((Get-FileHash "$dir\$($scopes[0]).txt").Hash -eq (Get-FileHash "$dir\$($scopes[1]).txt").Hash){throw 'World files unexpectedly equal'}
'PASS world A -> same name, distinct ID B -> renamed autosave A. In-memory session name simulation on isolated save copies.'
