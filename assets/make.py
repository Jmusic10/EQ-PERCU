# Genera la piel del plugin a partir de la imagen de referencia
from PIL import Image, ImageDraw
im = Image.open('assets/referencia.png').convert('RGB').resize((1672,941))
# iconos de la lista de presets -> blanco con transparencia
ys=[281,334,378,422,463,504,544,585]
strip=Image.new('RGBA',(52,44*8),(0,0,0,0))
for i,y in enumerate(ys):
    c=im.crop((1422,y-22,1474,y+22))
    a=c.convert('L').point(lambda v:0)
    px=c.load(); ap=a.load()
    for X in range(52):
        for Y in range(44):
            r,g,b=px[X,Y]; ap[X,Y]=max(0,min(255,(min(r,g,b)-45)*2))
    w=Image.new('RGBA',c.size,(255,255,255,0)); w.putalpha(a); strip.paste(w,(0,44*i))
strip.save('assets/icons.png')
d=ImageDraw.Draw(im)
def wipe(box,r,col): d.rounded_rectangle(box,r,fill=col)
wipe((19,193,1386,607),16,(9,9,11))          # grafico
wipe((1408,250,1648,608),10,(11,11,13))      # lista de presets
wipe((770,43,1042,80),4,(20,20,23))          # nombre de preset
for b in [(176,668,270,715),(176,728,270,775),(166,793,281,840)]: wipe(b,20,(16,15,17))
wipe((324,633,979,681),14,(14,14,16))        # barra de filtros
for x,y in [(455,765),(634,765),(816,765),(1088,755),(1250,755),(1411,755)]:
    r=51 if x<900 else 55; d.ellipse((x-r,y-r,x+r,y+r),fill=(14,13,15))
for x0,x1,y in [(403,507,814),(581,686,814),(765,869,814),(1034,1142,806),(1195,1306,806),(1357,1466,806)]:
    wipe((x0,y,x1,y+39),18,(10,10,12))
wipe((1516,672,1646,852),8,(13,13,15))       # medidor
im.save('assets/background.png',optimize=True)
