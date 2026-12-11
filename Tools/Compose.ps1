$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '..')
Add-Type -AssemblyName System.Drawing
$art=[Drawing.Image]::FromFile((Resolve-Path Assets/long-tail-panel.png).Path)
$approved=[Drawing.Image]::FromFile((Resolve-Path Artwork/Approved-Reference.png).Path)
function Color($value){[Drawing.ColorTranslator]::FromHtml($value)}
function Rect($x,$y,$w,$h){[Drawing.RectangleF]::new($x,$y,$w,$h)}
function Pen($col,$width){[Drawing.Pen]::new((Color $col),$width)}
function Fill($col,$x,$y,$w,$h){
 $b=[Drawing.SolidBrush]::new((Color $col));$script:g.FillRectangle($b,(Rect $x $y $w $h));$b.Dispose()
}
function Label($s,$x,$y,$w,$h,$size){
 $f=[Drawing.Font]::new('Segoe UI',$size,[Drawing.GraphicsUnit]::Pixel)
 $fmt=[Drawing.StringFormat]::new();$fmt.Alignment='Center';$fmt.LineAlignment='Center'
 $script:g.DrawString($s,$f,[Drawing.Brushes]::AliceBlue,(Rect $x $y $w $h),$fmt)
 $fmt.Dispose();$f.Dispose()
}
function Circle($x,$y,$value){
 $r=23;$outline=Pen '#3d466c' 4;$high=Pen '#e6ebff' 3
 $script:g.DrawArc($outline,($x-$r),($y-$r),46,46,135,270)
 if($value -gt 0){$script:g.DrawArc($high,($x-$r),($y-$r),46,46,135,[single](270*$value))}
 $box=Rect ($x-20) ($y-20) 40 40
 $steel=[Drawing.Drawing2D.LinearGradientBrush]::new($box,(Color '#6b7495'),(Color '#151929'),45.0)
 $script:g.FillEllipse($steel,$box)
 $a=(135+270*$value)*[math]::PI/180
 $c=[math]::Cos($a);$s=[math]::Sin($a)
 $script:g.DrawLine($high,[single]($x+12*$c),[single]($y+12*$s),[single]($x+18*$c),[single]($y+18*$s))
 $steel.Dispose();$high.Dispose();$outline.Dispose()
}
$jobs=@(
 @('default',960,600,'default'),@('minimum',640,400,'default'),@('maximum',1600,1000,'default'),
 @('assembled@3x',2304,1440,'default'),@('assembled@5x',3840,2400,'default'),
 @('controls-min',960,600,'min'),@('controls-max',960,600,'max'),@('freeze-on',960,600,'freeze'),
 @('bypass-on',960,600,'bypass')
)
$labels=@('DECAY','EARLY/LATE','DENSITY','MODULATION','PRE-DELAY','DAMPING','WIDTH','DISTANCE','FREEZE','MIX')
foreach($job in $jobs){
 $name,$w,$h,$mode=$job
 $b=[Drawing.Bitmap]::new($w,$h);$script:g=[Drawing.Graphics]::FromImage($b)
 $g.SmoothingMode='AntiAlias';$g.InterpolationMode='HighQualityBicubic';$g.TextRenderingHint='AntiAliasGridFit'
 $g.ScaleTransform($w/768.0,$h/480.0)
 $g.DrawImage($art,(Rect 0 0 768 480))
 $border=Pen '#7280ae' 1;$g.DrawRectangle($border,1,1,766,478)
 Label 'D. A  PRODUCTION' 18 24 189 25 14
 Label 'D E E P   S P A C E' 240 8 382 32 27
 Label 'A L G O R I T H M I C   R E V E R B' 240 40 382 16 11
 $value=switch($mode){'min'{0};'max'{100};default{65}}
 Label SIZE 660 22 101 26 21
 Label "$value%" 660 49 101 42 34
 $top=109;$bottom=377;$pointer=$bottom-($bottom-$top)*$value/100
 Fill '#050815' 694 $top 18 ($bottom-$top)
 if($value -gt 0){Fill '#bbc7ff' 699 $pointer 8 ($bottom-$pointer)}
 Fill '#abb7dd' 685 ($pointer-8) 36 16
 foreach($i in 0..10){$y=$bottom-($bottom-$top)*$i/10
  $g.DrawLine($border,721,[single]$y,728,[single]$y)
  Label "$($i*10)%" 730 ($y-6) 32 12 9
 }
 $values=@(.195,.65,.75,.25,.12,.50,.80,.40,0,.40)
 $strings=@('6.0 s','65%','75%','25%','30 ms','50%','80%','40%','OFF','40%')
 if($mode -eq 'min'){$values=@(0,0,0,0,0,0,0,0,0,0);$strings=@('0.2 s','0%','0%','0%','0 ms','0%','0%','0%','OFF','0%')}
 if($mode -eq 'max'){$values=@(1,1,1,1,1,1,1,1,0,1);$strings=@('30.0 s','100%','100%','100%','250 ms','100%','100%','100%','OFF','100%')}
 if($mode -eq 'freeze'){$strings[8]='ON'}
 for($i=0;$i -lt 10;$i++){
  $x=13+64*$i;Label $labels[$i] $x 290 64 17 $(if($i -eq 3){8}else{10})
  if($i -eq 8){Fill '#313b64' ($x+4) 331 54 23;Label $strings[$i] ($x+4) 331 54 23 11}
  else{Circle ($x+31) 338 $values[$i];Label $strings[$i] $x 371 64 17 13}
 }
 $displays=@('EARLY REFLECTIONS','DECAY ENVELOPE','STEREO CORRELATION','LOW-BAND WET')
 for($i=0;$i -lt 4;$i++){
  $x=13+162*$i
  Fill '#0b1027' $x 204 157 66;$g.DrawRectangle($border,$x,204,157,66)
  Label $displays[$i] ($x+2) 207 153 14 10
  if($i -ge 2){Fill '#252d4a' ($x+12) 232 133 7;Label IDLE ($x+12) 245 133 13 9}
 }
 Label MODEL 18 252 36 12 7;Label MODEL 180 252 36 12 7
 $scene=Pen '#c6d2ff' 1.4
 for($i=0;$i -lt 8;$i++){$x=26+$i*(10+$value*.06);$g.DrawLine($scene,[single]$x,251,[single]$x,[single](223+$i*2.52))}
 $decay=if($mode -eq 'min'){.2}elseif($mode -eq 'max'){30}else{6}
 $curve=for($i=0;$i -le 135;$i++){[Drawing.PointF]::new((184+$i),(250-26*[math]::Pow(10,-3*($i/135)*6/$decay)))}
 $g.DrawLines($scene,[Drawing.PointF[]]$curve);$scene.Dispose()
 $g.DrawLine($border,13,402,754,402);$g.DrawLine($border,656,14,656,390)
 Label PRESET 21 421 55 29 11
 $bypass=if($mode -eq 'bypass'){'BYPASS ON'}else{'BYPASS OFF'}
 foreach($button in @(@('SIGNATURE START',82,282),@('<',380,39),@('>',425,39),@('SAVE',472,68),@($bypass,586,150))){
  $title,$x,$bw=$button
  Fill '#19213d' $x 421 $bw 29;$g.DrawRectangle($border,$x,421,$bw,29);Label $title $x 421 $bw 29 12
 }
 $b.Save((Join-Path $PWD "QA/$name.png"))
 $border.Dispose();$g.Dispose();$b.Dispose()
}
$preview=[Drawing.Image]::FromFile((Resolve-Path QA/default.png).Path)
$b=[Drawing.Bitmap]::new(1536,514);$script:g=[Drawing.Graphics]::FromImage($b)
$g.Clear((Color '#090d20'))
Label 'Approved reference' 0 0 768 30 16
Label 'Independent assembly' 768 0 768 30 16
$g.DrawImage($approved,0,32,768,480)
$g.DrawImage($preview,768,32,768,480)
$b.Save((Join-Path $PWD 'QA/reference-comparison.png'))
$g.Dispose();$b.Dispose();$art.Dispose();$approved.Dispose();$preview.Dispose()
