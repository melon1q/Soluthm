import json,struct,zlib,zipfile
from pathlib import Path
root=Path(__file__).parent

def png(w,h,fn):
 raw=b''.join(b'\0'+bytes(v for x in range(w) for v in fn(x,y)) for y in range(h))
 def chunk(k,d):return struct.pack('>I',len(d))+k+d+struct.pack('>I',zlib.crc32(k+d))
 return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')
# Small repeating geometric source assets are shared by all layers.
assets={'panel':png(64,64,lambda x,y:(13+x//5,13,40+y//3,255)), 'white':png(1,1,lambda x,y:(255,255,255,255)),
'grid':png(128,128,lambda x,y:(75,220,255,80 if x%32==0 or y%32==0 else 0))}
resources={k:f'assets/images/{k}.png' for k in assets}
manifest=dict(format='SevenMania.Skin',formatVersion=1,id='sevenmania.neon-pulse',name='NEON PULSE',author='SevenMania Custom',skinVersion='1.0.0',description='Independent cyan and magenta geometric overlay skin. Original assets are untouched.',resolution=dict(width=1920,height=1080),supportedScreens=['select','play','result'],resourcePaths=resources)
cyan=(71,235,255);pink=(255,73,172);white=(235,247,255)
def image(id,x,y,w,h,res='white',color=white,opacity=1,z=0):
 return dict(id=id,type='image',resource=res,x=x,y=y,width=w,height=h,tint=dict(zip(('r','g','b'),color)),opacity=opacity,z=z)
def text(id,value,x,y,w=1100,size=32,color=white,binding='',kind='text',align='left'):
 e=dict(id=id,type=kind,text=value,x=x,y=y,width=w,height=size+18,font='Segoe UI',fontSize=size,tint=dict(zip(('r','g','b'),color)),z=10,align=align)
 if binding:e.update(binding=binding,default=value)
 return e
screens={}
for screen,label in [('select','MUSIC ARCHIVE'),('play','LIVE SESSION'),('result','SESSION COMPLETE')]:
 # Select panel stays left of the interactive song list. Play uses side panels only.
 e=[image('top',0,0,1920,8,color=cyan),image('bottom',0,1072,1920,8,color=pink),image('brand-panel',20,18,650,72,'panel'),text('brand','SEVENMANIA  /  NEON PULSE',40,30,620,28,cyan)]
 if screen=='select':
  e += [image('main-panel',16,110,1230,700,'panel'),image('grid',16,110,1230,700,'grid',opacity=.25),image('accent',16,110,8,700,color=pink),text('section','01  /  '+label,52,136,1100,28,pink),text('title','SELECT A TRACK',52,210,1140,64,white,'song.title'),text('artist','ARTIST',56,305,1100,32,cyan,'song.artist'),text('bpm-label','TEMPO / BPM',56,410,400,24,pink),text('bpm','--',56,446,450,68,white,'song.bpm','number'),text('level-label','CHART LEVEL',650,410,500,24,pink),text('level','--',650,446,500,68,cyan,'chart.levelText'),text('footer','READY TO MAKE SOME NOISE',56,680,1100,26,pink)]
 elif screen=='play':
  e += [image('side-left',16,120,300,570,'panel',opacity=.92),image('side-accent',16,120,5,570,color=cyan),text('live','LIVE / NEON',38,145,260,26,pink),text('score-label','SCORE',38,215,260,22,cyan),text('score','0000000',38,252,260,36,white,'play.score','number'),text('combo-label','COMBO',38,330,260,22,cyan),text('combo','0',38,366,260,52,pink,'play.combo','number'),text('gauge-label','GAUGE %',38,457,260,22,cyan),text('gauge','--',38,494,260,38,white,'play.gauge','number'),text('track','NOW PLAYING',700,30,1180,28,white,'song.title',align='right')]
 else:
  e += [image('result-panel',260,120,1400,830,'panel'),image('result-grid',260,120,1400,830,'grid',opacity=.2),image('result-accent',260,120,1400,5,color=pink),text('section',label,310,165,1300,38,cyan),text('title','TRACK',310,235,1300,44,white,'song.title'),text('score','000000',310,350,1000,112,white,'result.score','number'),text('rank-label','RANK',1320,355,290,22,pink),text('rank','--',1320,400,290,96,cyan,'result.rank'),text('clear','--',310,560,1250,48,pink,'result.clearType'),text('max-label','MAX COMBO',310,690,750,24,cyan),text('max-combo','0',310,730,750,66,white,'result.maxCombo','number'),text('footer','NEON PULSE / THANK YOU FOR PLAYING',310,868,1250,24,pink)]
 for item in e:
  if item['type']=='number':item['numberFormat']=dict(decimals=1 if item.get('binding') in ('song.bpm','play.gauge') else 0,grouping=item.get('binding') in ('play.score','result.score'))
 screens[screen]=dict(screen=screen,elements=e)
with zipfile.ZipFile(root/'NeonPulse.semaskin','w',zipfile.ZIP_DEFLATED) as z:
 for name,obj in [('manifest.json',manifest)]+[(f'screens/{k}.json',v) for k,v in screens.items()]:z.writestr(name,json.dumps(obj,ensure_ascii=False).encode('utf-8'))
 for key,data in assets.items():z.writestr(resources[key],data)
print(root/'NeonPulse.semaskin')
