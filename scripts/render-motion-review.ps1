param([double]$Start=2,[string]$Output='out/visual-review.png')
Add-Type -AssemblyName System.Drawing
$frames=Get-Content out/visual-motion-review.json | ConvertFrom-Json
$bmp=New-Object Drawing.Bitmap 1500,1200
$g=[Drawing.Graphics]::FromImage($bmp); $g.SmoothingMode='AntiAlias'; $g.Clear([Drawing.Color]::FromArgb(17,30,44))
$font=New-Object Drawing.Font 'Arial',13
$white=[Drawing.Brushes]::White; $ground=New-Object Drawing.Pen ([Drawing.Color]::FromArgb(70,90,105)),1
$links=@('hips,spine','spine,spine1','spine1,chest','chest,neck','neck,neck1','neck1,head')
foreach($s in @('left','right')){$links+=@("hips,$($s)Thigh","$($s)Thigh,$($s)Shin","$($s)Shin,$($s)Foot","$($s)Foot,$($s)Toe","neck,$($s)Shoulder","$($s)Shoulder,$($s)Arm","$($s)Arm,$($s)Forearm","$($s)Forearm,$($s)Hand")}
for($row=0;$row -lt 4;$row++){
 $kind=if($row -lt 2){'actual'}else{'fit'}; $axis=if($row%2 -eq 0){2}else{0};$label=if($axis -eq 2){'SIDE'}else{'FRONT'}
 $g.DrawString("$kind $label (captured Fallout skeleton)",$font,$white,10,($row*300+5))
 for($col=0;$col -lt 6;$col++){
  $frame=$frames[[int](($Start+$col/6)*6)];$p=$frame.$kind;$ox=125+$col*250;$oy=285+$row*300
  $g.DrawLine($ground,($col*250),$oy,(($col+1)*250),$oy)
  $g.DrawString(('{0:F2}s' -f $frame.t),$font,$white,($col*250+160),($row*300+25))
  foreach($link in $links){$names=$link.Split(',');$a=$p.($names[0]);$b=$p.($names[1]);if(!$a -or !$b){continue};$color=if($link.Contains('left')){[Drawing.Color]::Aquamarine}else{[Drawing.Color]::LightSkyBlue};$pen=New-Object Drawing.Pen $color,6
   $g.DrawLine($pen,[single]($ox+$a[$axis]*130),[single]($oy-$a[1]*140),[single]($ox+$b[$axis]*130),[single]($oy-$b[1]*140));$pen.Dispose()
  }
  $h=$p.head;$g.FillEllipse($white,[single]($ox+$h[$axis]*130-10),[single]($oy-$h[1]*140-12),20,24)
 }
}
$bmp.Save([IO.Path]::GetFullPath($Output));$g.Dispose();$bmp.Dispose()
