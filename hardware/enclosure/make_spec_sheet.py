#!/usr/bin/env python3
"""One-page dimension sheet for the PianoGlint enclosure."""
from PIL import Image, ImageDraw, ImageFont

W,H=2300,1500
BG=(245,242,236); INK=(28,32,36); MUT=(110,106,98); ACC=(181,101,29)
LIGHT=(228,222,211); PALE=(250,248,244); GRID=(205,198,187)
CN='/System/Library/Fonts/STHeiti Medium.ttc'
EN='/System/Library/Fonts/Supplemental/Arial.ttf'
ENB='/System/Library/Fonts/Supplemental/Arial Bold.ttf'
def F(path,size):
    return ImageFont.truetype(path,size)
f_title=F(CN,46); f_sub=F(EN,23); f_h=F(CN,25); f_l=F(CN,20); f_s=F(CN,17)
f_num=F(EN,18); f_numb=F(ENB,18); f_tiny=F(EN,14); f_mono=F(EN,16)
im=Image.new('RGB',(W,H),BG); d=ImageDraw.Draw(im)

def text(x,y,s,font,fill=INK,anchor='la'):
    d.text((x,y),s,font=font,fill=fill,anchor=anchor)
def rect(x0,y0,x1,y1,r=0,outline=INK,width=2,fill=None):
    if r: d.rounded_rectangle((x0,y0,x1,y1),radius=r,outline=outline,width=width,fill=fill)
    else: d.rectangle((x0,y0,x1,y1),outline=outline,width=width,fill=fill)
def line(x0,y0,x1,y1,fill=INK,width=1):
    d.line((x0,y0,x1,y1),fill=fill,width=width)
def arrow(x,y,ang,size=7,fill=INK):
    import math
    a=math.radians(ang)
    p=[(x,y),(x-size*math.cos(a-0.4),y-size*math.sin(a-0.4)),(x-size*math.cos(a+0.4),y-size*math.sin(a+0.4))]
    d.polygon(p,fill=fill)
def dimh(x0,x1,y,label,above=True,font=f_num,color=INK):
    line(x0,y,x1,y,color,1)
    line(x0,y-7,x0,y+7,color,1); line(x1,y-7,x1,y+7,color,1)
    arrow(x0,y,180,7,color); arrow(x1,y,0,7,color)
    tw=d.textlength(label,font=font)
    text((x0+x1)/2,y-24 if above else y+8,label,font,color,'ma')
def dimv(x,y0,y1,label,left=True,font=f_num,color=INK):
    line(x,y0,x,y1,color,1)
    line(x-7,y0,x+7,y0,color,1); line(x-7,y1,x+7,y1,color,1)
    arrow(x,y0,90,7,color); arrow(x,y1,270,7,color)
    text(x-10 if left else x+10,(y0+y1)/2,label,font,color,'rm' if left else 'lm')

# header
text(90,52,'PianoGlint 12V 灯带控制器外壳',f_title)
text(92,116,'3D printed enclosure  ·  76 × 40 × 35 mm  ·  PETG  ·  v1.0  ·  2026-11-28',f_sub,MUT)
line(90,160,2210,160,INK,2)
text(2210,120,'单位 mm',f_s,MUT,'ra')

SC=9
# ---------------- FRONT ----------------
ox,oy=120,240
text(ox,oy-42,'前视  FRONT',f_h)
# total face 40 x 35 incl lid
rect(ox,oy,ox+40*SC,oy+35*SC,18,INK,2)
line(ox,oy+3*SC,ox+40*SC,oy+3*SC,MUT,1)
text(ox+40*SC+8,oy+1.4*SC,'盖板 3',f_s,MUT)
# USB slots
for yc in (13.65,26.35):
    cx=ox+yc*SC; cz=oy+(35-6.35)*SC
    rect(cx-5.4*SC,cz-2.6*SC,cx+5.4*SC,cz+2.6*SC,10,LIGHT,1)
    rect(cx-4.8*SC,cz-2.0*SC,cx+4.8*SC,cz+2.0*SC,8,INK,2,PALE)
# logo
text(ox+10*SC,oy+(35-19)*SC,'PianoGlint',F(ENB,20),INK,'mm')
# DC jack above the right USB-C
jx=ox+23.5*SC; jz=oy+(35-20)*SC
rect(jx-4.6*SC,jz-4.6*SC,jx+4.6*SC,jz+4.6*SC,40,LIGHT,1)
d.ellipse((jx-4.1*SC,jz-4.1*SC,jx+4.1*SC,jz+4.1*SC),fill=(35,35,38))
text(jx,jz-6.9*SC,'+',F(ENB,26),INK,'mm')
# dims
dimh(ox,ox+40*SC,oy+35*SC+50,'40')
dimv(ox-50,oy+3*SC,oy+35*SC,'32')
dimv(ox-18,oy,oy+35*SC,'35')
# port dims
text(ox+13.65*SC,oy+35*SC+72,'13.65',f_num,ACC,'ma')
text(ox+26.35*SC,oy+35*SC+72,'26.35',f_num,ACC,'ma')
line(ox+13.65*SC,oy+35*SC+8,ox+13.65*SC,oy+35*SC+28,ACC,1)
line(ox+26.35*SC,oy+35*SC+8,ox+26.35*SC,oy+35*SC+28,ACC,1)
text(ox+40*SC+12,oy+(35-6.35)*SC,'USB-C 9.6×4.0\nz = 6.35',f_s,MUT)
text(ox+40*SC+12,oy+(35-20)*SC,'DC Ø9.2\nz = 20',f_s,MUT)
text(ox+23.5*SC,oy+35*SC+104,'23.5',f_num,ACC,'ma')
line(ox+23.5*SC,oy+35*SC+8,ox+23.5*SC,oy+35*SC+28,ACC,1)
text(ox,oy+35*SC+130,'四角 R4 · 壁厚 2.0',f_s,MUT)

# ---------------- REAR ----------------
ox,oy=620,240
text(ox,oy-42,'后视  REAR',f_h)
rect(ox,oy,ox+40*SC,oy+35*SC,18,INK,2)
line(ox,oy+3*SC,ox+40*SC,oy+3*SC,MUT,1)
# MR30 recess/opening
cx=ox+20.0*SC; cz=oy+(35-22)*SC
rect(cx-6.9*SC,cz-3.4*SC,cx+6.9*SC,cz+3.4*SC,14,LIGHT,1)
rect(cx-6.2*SC,cz-2.7*SC,cx+6.2*SC,cz+2.7*SC,10,INK,2,(226,170,80))
rect(cx-5.4*SC,cz-2.1*SC,cx+5.4*SC,cz+2.1*SC,8,(30,30,30),1,(30,30,30))
for dx in (-3.5,0,3.5):
    r=1.2*SC; xx=cx+dx*SC
    d.ellipse((xx-r,cz-r,xx+r,cz+r),outline=(210,170,95),width=3)
# pin1 dot
d.ellipse((cx-4.7*SC-7,cz-3.4*SC-7,cx-4.7*SC+7,cz-3.4*SC+7),fill=INK)
# dims
dimh(ox,ox+40*SC,oy+35*SC+50,'40')
dimv(ox-50,oy+3*SC,oy+35*SC,'32')
dimv(ox-18,oy,oy+35*SC,'35')
dimh(ox,cx,oy+35*SC+88,'20',False,f_num,ACC)
dimv(ox+40*SC+45,oy+35*SC,cz,'22',False,f_num,ACC)
text(ox,oy+35*SC+120,'MR30 12.4×5.4 · z=22  ·  尾面中心',f_s,MUT)
# finger notch in rear wall top
rect(ox+5*SC,oy,ox+17*SC,oy+3*SC,3,LIGHT,1)
text(ox+18*SC,oy+1.5*SC,'指扣',f_tiny,MUT)

# ---------------- TOP ----------------
ox,oy=120,780; TS=8
text(ox,oy-42,'俯视  TOP（盖板）',f_h)
rect(ox,oy,ox+76*TS,oy+40*TS,32,INK,2)
rect(ox+2*TS,oy+2*TS,ox+74*TS,oy+38*TS,26,GRID,1)
# rear-left finger notch (lid rear edge x=0; y=5..17)
rect(ox-2,oy+5*TS,ox+4*TS,oy+17*TS,3,LIGHT,1)
line(ox,oy+11*TS,ox+4*TS,oy+11*TS,MUT,1)
text(ox+8*TS,oy+11*TS,'指扣 FINGER NOTCH',f_s,MUT)
# front/rear edges
text(ox+76*TS,oy+40*TS+12,'FRONT 前（USB-C + DC）',f_s,MUT,'ra')
text(ox+22,oy+22,'REAR 后（MR30）',f_s,MUT)

# dims
dimh(ox,ox+76*TS,oy+40*TS+55,'76')
dimv(ox-50,oy,oy+40*TS,'40')
text(ox+20*TS,oy+20*TS,'卡扣盖 · 无螺丝',f_s,MUT,'mm')

# ---------------- SECTION ----------------
ox,oy=760,780; SS=8
text(ox,oy-42,'A–A 剖面  SECTION  (y = 20.0)',f_h)
rect(ox,oy,ox+76*SS,oy+35*SS,0,INK,2)
d.rectangle((ox,oy,ox+76*SS,oy+2*SS),fill=LIGHT)
d.rectangle((ox,oy+32*SS,ox+76*SS,oy+35*SS),fill=LIGHT)
d.rectangle((ox,oy,ox+2*SS,oy+35*SS),fill=LIGHT)
d.rectangle((ox+74*SS,oy,ox+76*SS,oy+35*SS),fill=LIGHT)
# S3 pcb
d.rectangle((ox+11.9*SS,oy+(35-4.6)*SS,ox+73.4*SS,oy+(35-3.0)*SS),fill=(210,200,180),outline=INK,width=1)
# power pcb (turned 180: front edge at 74)
d.rectangle((ox+14.5*SS,oy+(35-14.5)*SS,ox+74*SS,oy+(35-12.9)*SS),fill=(210,200,180),outline=INK,width=1)
# MR30 body + clamp at rear
d.rectangle((ox+0.8*SS,oy+(35-24.45)*SS,ox+16.2*SS,oy+(35-19.55)*SS),fill=(226,170,80),outline=INK,width=1)
d.rectangle((ox+2*SS,oy+(35-28.1)*SS,ox+8*SS,oy+(35-17.2)*SS),outline=ACC,width=2)
# DC jack body at front (centre z=20)
d.rectangle((ox+60*SS,oy+(35-25.5)*SS,ox+74*SS,oy+(35-14.5)*SS),fill=(205,195,178),outline=INK,width=1)
d.rectangle((ox+68*SS,oy+(35-24.4)*SS,ox+75.5*SS,oy+(35-15.6)*SS),fill=(35,35,38),outline=INK,width=1)
# front USB centre guide
d.rectangle((ox+73.45*SS,oy+(35-9.0)*SS,ox+74*SS,oy+(35-2.0)*SS),fill=PALE,outline=INK,width=1)
# labels
text(ox+20*SS,oy+(35-2.7)*SS,'ESP32-S3',f_s,MUT)
text(ox+30*SS,oy+(35-13.8)*SS,'12V 电源板 / 已掉头',f_s,MUT)
text(ox+9*SS,oy+(35-29.5)*SS,'MR30 压座',f_s,ACC)
text(ox+34*SS,oy+(35-22.5)*SS,'MR30',f_s,ACC)
text(ox+62*SS,oy+(35-26.5)*SS,'DC 5.5',f_s,MUT)
# dims
dimh(ox,ox+76*SS,oy+35*SS+45,'76')
dimv(ox-50,oy,oy+35*SS,'35')
dimv(ox+76*SS+45,oy+(35-32)*SS,oy+35*SS,'3')
for zz,lab in [(22.0,'22'),(20.0,'20'),(32,'32')]:
    yy=oy+(35-zz)*SS
    line(ox+76*SS,yy,ox+76*SS+20,yy,MUT,1)
    text(ox+76*SS+24,yy,lab,f_tiny,MUT,'lm')
# lid lip + snap bead + base groove (front and rear)
for xx,side in [(2.1,'rear'),(72.7,'front')]:
    d.rectangle((ox+xx*SS,oy+(35-32)*SS,ox+(xx+1.2)*SS,oy+(35-29.5)*SS),outline=ACC,width=1,fill=(238,230,215))
    if side=='rear':
        d.rectangle((ox+1.7*SS,oy+(35-31.1)*SS,ox+2.1*SS,oy+(35-30.4)*SS),fill=ACC)
        d.rectangle((ox+1.5*SS,oy+(35-31.1)*SS,ox+2.0*SS,oy+(35-30.4)*SS),outline=INK,width=1)
    else:
        d.rectangle((ox+73.9*SS,oy+(35-31.1)*SS,ox+74.3*SS,oy+(35-30.4)*SS),fill=ACC)
text(ox+2*SS,oy+(35-33.5)*SS,'卡扣盖',f_tiny,ACC)
text(ox,oy+35*SS+82,'S3 3.0–4.6 · 电源板 12.9–14.5 · MR30 中心 22 · DC 中心 20 · 盖板 32–35',f_s,MUT)
# gap bracket
y1=oy+(35-4.6)*SS; y2=oy+(35-12.9)*SS
line(ox+66*SS,y1,ox+68*SS,y1,ACC,1); line(ox+66*SS,y2,ox+68*SS,y2,ACC,1)
line(ox+67*SS,y1,ox+67*SS,y2,ACC,1)
text(ox+69*SS,(y1+y2)/2,'8.3',f_num,ACC,'lm')

# ---------------- PINOUT ----------------
px,py=1560,220
text(px,py,'MR30 引脚（从外壳外侧看）',f_h)
rect(px,py+50,px+560,py+250,10,LIGHT,1)
# face 11.9 x 4.9 scaled 18
fw,fh=11.9*18,4.9*18
fx,fy=px+60,py+95
rect(fx,fy,fx+fw,fy+fh,10,(60,45,20),2,(226,170,80))
rect(fx+0.45*18,fy+0.45*18,fx+fw-0.45*18,fy+fh-0.45*18,8,(30,30,30),1,(30,30,30))
labels=['1','2','3']
for i,(dy,lab) in enumerate(zip((1.85,4.65,7.45),labels)):
    cx=fx+0.85*18+dy*18 - 0.85*18
for i,frac in enumerate((0.205,0.5,0.795)):
    cx=fx+fw*frac; cy=fy+fh/2; r=1.25*18
    d.ellipse((cx-r,cy-r,cx+r,cy+r),outline=(220,180,105),width=4)
    text(cx,fy-32,labels[i],F(ENB,22),ACC,'mm')
text(fx+fw+30,fy+10,'1  +12V',F(ENB,22),INK)
text(fx+fw+30,fy+45,'2  GND',F(ENB,22),INK)
text(fx+fw+30,fy+80,'3  DIN → GPIO18',F(ENB,22),INK)
text(px+20,py+300,'MR30 在尾面中心；12V/GND 从前部接线柱引到尾部。母座装壳、公头接灯带；',f_s,MUT)
text(px+20,py+328,'若灯带为 4 线（BI），BI 在灯带端接 GND。',f_s,MUT)

# ---------------- TABLE ----------------
tx,ty=1560,585
text(tx,ty,'关键尺寸 / DIMENSIONS',f_h)
rows=[('外形（含盖）','76 × 40 × 35 mm'),('底壳 / 盖板','76×40×32 / 76×40×3'),
      ('内腔','72 × 36 × 30 mm'),('壁厚 / 底板','2.0 / 2.0 mm'),
      ('S3 PCB','61.5 × 28.3（含 USB 头 63.7）'),('12V 电源板','59.5 × 25.8 mm'),
      ('S3 → 电源板','8.3 mm'),('MR30 座','11.9 × 4.9 × 15.4 mm'),
      ('MR30 开孔','12.4 × 5.4 mm，中心 y=20 / z=22'),('DC 座孔','Ø9.2，中心 y=23.5 / z=20'),('电源板','掉头 180°，DC 与 USB 同面'),
      ('顶盖','卡扣 + 后部指扣（无螺丝）'),('压座螺丝','2 × M2.5×8')]
y=ty+45
for i,(a,b) in enumerate(rows):
    if i%2==0: d.rectangle((tx-8,y-4,tx+610,y+30),fill=(250,248,244))
    text(tx,y,a,f_l,MUT)
    bf = f_s if any('\u4e00' <= ch <= '\u9fff' for ch in b) else f_num
    text(tx+610,y,b,bf,INK,'ra')
    y+=34
# print settings
py2=y+30
text(tx,py2,'打印 / PRINT',f_h)
lines=['0.2 mm 层高 · 4 圈壁 · 15–20% 填充','底壳竖放，无需支撑；盖板正面朝下（top down）；','压座平放，压盖压紧垫朝上（pad up）。','先打印 fit_check 试装 MR30 / USB / DC。']
for i,s in enumerate(lines):
    text(tx,py2+42+i*28,s,f_s,INK if i<3 else ACC)

# footer
text(90,1450,'PianoGlint · 12V WS2815 灯带控制器 · 设计文件 hardware/enclosure · 尺寸单位 mm',f_s,MUT)
line(90,1435,2210,1435,GRID,1)
im.save('spec_sheet.png')
print('saved spec_sheet.png', im.size)
