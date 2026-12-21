<#
.SYNOPSIS
  Makes MANUAL.pdf (printable, A4) from MANUAL.md.

.DESCRIPTION
  Run after every change to MANUAL.md, and commit both files together.
  1. MANUAL.md -> HTML with PowerShell 7's built-in ConvertFrom-Markdown
     (Markdig; headings get the same anchors as on GitHub, so the links in
     the contents work in the PDF too).
  2. The HTML gets a print stylesheet: A4, page numbers, each chapter on a
     new page, tables kept together where they fit.
  3. Headless Microsoft Edge prints it to MANUAL.pdf.
  Needs PowerShell 7 (pwsh) and Microsoft Edge; nothing to install.

.EXAMPLE
  pwsh -File tools\make_manual.ps1
#>
$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Run with PowerShell 7 (pwsh): ConvertFrom-Markdown is needed.' }

$Root = Split-Path -Parent $PSScriptRoot
$Md = Join-Path $Root 'MANUAL.md'
$Pdf = Join-Path $Root 'MANUAL.pdf'
$Edge = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe",
          "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $Edge) { throw 'Microsoft Edge not found.' }

$text = Get-Content -Raw -Encoding utf8 $Md
# The link to the PDF itself means nothing inside the PDF: drop that paragraph.
$text = $text -replace '(?m)^A printable copy of this manual is \[MANUAL\.pdf\]\(MANUAL\.pdf\)\.\r?\n', ''
$body = (ConvertFrom-Markdown -InputObject $text).Html
# Heading anchors as GitHub makes them, so the same links work on GitHub and in the
# PDF: Markdig drops a leading number ("1. Safety" -> "safety"), GitHub keeps it
# ("1-safety"). GitHub: lower case, punctuation removed, spaces -> hyphens.
$body = [regex]::Replace($body, '<h([1-6]) id="[^"]*">(.*?)</h\1>', {
  param($m)
  $plain = [System.Net.WebUtility]::HtmlDecode(($m.Groups[2].Value -replace '<[^>]+>', ''))
  $slug = ($plain.ToLowerInvariant() -replace '[^\p{L}\p{N}\- ]', '') -replace ' ', '-'
  "<h$($m.Groups[1].Value) id=""$slug"">$($m.Groups[2].Value)</h$($m.Groups[1].Value)>"
})
$title = if ($text -match '(?m)^# (.+)$') { $Matches[1].Trim() } else { 'Manual' }

$css = @'
@page {
  size: A4;
  margin: 18mm 16mm 20mm 16mm;
  @bottom-center { content: counter(page) " / " counter(pages); font: 9pt "Segoe UI", Arial, sans-serif; color: #777; }
}
html { font: 10.5pt/1.45 "Segoe UI", Arial, sans-serif; color: #222; }
body { margin: 0; }
h1 { font-size: 24pt; color: #c8102e; margin: 0 0 4pt; }
h1 + p { font-size: 12pt; margin-top: 0; }
h2 { font-size: 16pt; color: #c8102e; border-bottom: 1.5pt solid #c8102e; padding-bottom: 3pt; margin: 22pt 0 6pt;
     break-after: avoid; }
h2[id="contents"] { margin-top: 18pt; }
h2[id="1-safety"] { break-before: page; margin-top: 0; }  /* title page with the contents on its own */
h3 { font-size: 12.5pt; margin: 14pt 0 4pt; break-after: avoid; }
p, li { orphans: 3; widows: 3; }
ul, ol { padding-left: 18pt; }
a { color: #222; text-decoration: none; }
table { border-collapse: collapse; width: 100%; margin: 6pt 0 10pt; break-inside: avoid; font-size: 10pt; }
th, td { border: 0.75pt solid #bbb; padding: 4pt 6pt; text-align: left; vertical-align: top; }
td:first-child, th:first-child { white-space: nowrap; }
th { background: #f0f0f0; }
thead { display: table-header-group; }
tr { break-inside: avoid; }
code { font-family: Consolas, monospace; font-size: 9.5pt; background: #f3f3f3; padding: 0 2pt; }
strong { color: #000; }
'@

$html = @"
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>$([System.Net.WebUtility]::HtmlEncode($title))</title>
<style>
$css
</style>
</head>
<body>
$body
</body>
</html>
"@

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("manual_" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
  $htmlFile = Join-Path $tmp 'manual.html'
  Set-Content -Path $htmlFile -Value $html -Encoding utf8
  $uri = ([System.Uri]$htmlFile).AbsoluteUri
  $outFile = Join-Path $tmp 'manual.pdf'
  # A profile of its own, so an open Edge window doesn't take over the job.
  $edgeArgs = @('--headless=new', '--disable-gpu', '--no-first-run', '--no-pdf-header-footer',
            "--user-data-dir=$(Join-Path $tmp 'profile')", "--print-to-pdf=$outFile", $uri)
  $p = Start-Process -FilePath $Edge -ArgumentList $edgeArgs -Wait -PassThru -WindowStyle Hidden
  if (-not (Test-Path $outFile)) { throw "Edge did not write the PDF (exit code $($p.ExitCode))." }
  Copy-Item -Force $outFile $Pdf
  $kb = [math]::Round((Get-Item $Pdf).Length / 1KB)
  Write-Host "Manual: $Pdf ($kb KB)"
} finally {
  Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
