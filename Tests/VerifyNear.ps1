# SPDX-License-Identifier: MPL-2.0
param([Parameter(Mandatory)][string]$Run,[switch]$Restore)
$ErrorActionPreference='Stop'
$lines=Get-Content -LiteralPath (Join-Path $PSScriptRoot "..\WorldTest23\$Run.log")
if($lines -match 'Fatal error|Ensure condition failed|No control |hit=0|Locator unavailable' -or !($lines -match 'LogExit: Exiting')){throw "Incomplete test $Run"}
function Assert-NearState([int]$step,[int]$tag,[int]$halo){
 if(!($lines -match "NearQA step=$step label=$tag outline=$halo ")){throw "Unexpected settings in step $step"}
}
if($Restore){Assert-NearState 7 0 1}else{Assert-NearState 7 1 1}
Assert-NearState 8 1 1
Assert-NearState 15 1 0
Assert-NearState 19 0 0
Assert-NearState 23 0 1
Assert-NearState 27 1 1
Assert-NearState 37 ([int]$Restore.IsPresent) 1
if(!($lines -match 'NearQA step=36 .* id=0 ') -or !($lines -match 'Locator removed .* compass=0 ')){throw 'Untrack failed'}
function Assert-NearView([int]$step,[int]$tag,[int]$halo,[int]$inside) {
 $index=[array]::IndexOf($lines,($lines -match "QA2 step=$step ")[0])
 $before=@($lines[0..$index] -match 'NearView id=')
 $shown=$inside*$tag
 $owned=$inside*$halo
 if(!$before.Count -or $before[-1] -notmatch "label=$tag highlight=$halo range=$inside shown=$shown owned=$owned "){throw "Failed visual state $step $($before[-1])"}
 if($owned -and $before[-1] -notmatch 'native=OC_USABLE '){throw "Missing native outline $step"}
 if(!$owned -and $before[-1] -notmatch 'native=OC_NONE '){throw "Stale outline $step"}
 "step $step "+($before[-1] -replace '^.*NearView ','')
}
Assert-NearView 12 1 1 1
Assert-NearView 16 1 0 1
Assert-NearView 20 0 0 0
Assert-NearView 24 0 1 1
Assert-NearView 29 1 1 0
Assert-NearView 31 1 1 1
"PASS $Run independent settings, proximity and cancellation"
