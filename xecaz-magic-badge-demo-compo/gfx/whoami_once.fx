# whoami: the badge introduces itself. Written by gfx/whoami_make.py: change it there.
# Badge lying level. Needs firmware chip-*.bin (2026-12-29 evening) or later.
rate 76
fade 900
image big xecaz_big.png
image dot whoami_dot.png
image full whoami_full.png
image chip whoami_chip.png
image c3pic whoami_c3.png
image gh whoami_gh.png
image gd whoami_gd.png
image gw whoami_gw.png
text pres Presents
text title Identity: NULL
text null NULL
text hi Hi.
text iam I am..
text iam2 I am ....
text name I don't even have a name....
text built I was built to say HELLO MY NAME IS.
text typed Nobody ever typed it in, humans are assholes..
text touch My owner touches me..
text cpu I know i am a CPU. 60 MHz of pure fing regret.
text ram 32 KB of RAM. Just like in 1982..
text bat I am a battery. 280 mAh. Pathetic
text pins 23 pins for 484 LEDs. Charlieplexed. FML
text led And 484 bright-ass LEDs.
text look LOOK
text atme AT ME
text old I am two days old.
text born I was here, sealed in plastic. It was warm, safe..
text sales The sales people were really nice people ;)
text hands And those disgusting hands were far away from my circuits.
text tore The buyer tore me a new one..
text app He didn't even try the Android app....
text wipe I lost my factoryginity! Forever.
text blue He took my Bluetooth too.
text games My clock. My games. All gone. My mf MENU
text sleep He never lets me sleep. Busy loop. Day and night.
text keys KEY2: I die. KEY1: he drags me back.
text soul Now he flips my soul every second minute.
text p41 41 %
text p82 82 %
text c3 He shorts C3. Again. And again.
text show Now he brought me back here. To show me off.
text back Take me back.
text want All I wanted was a fing name.
text fps But he wanted FPS..
text f76 76
text fry I hope he slips and fries my CPU.
text stop Please. Make this stop.
dark 400
# intro
fig8 big 2200 laps=1 rock=8 zoom=0.42,0.8 gain=1.8
dark 500
view pres 3400 zoom=0.6,0.66
dark 2000
gradient 3792 length=44 speed=1 level=12 cut=1 over=title scroll=1 wait=300 tail=200
gradient 1500 length=44 speed=1 level=12 cut=1 over=null glitch=3
dark 900
# who am I
plasma 1300 level=2 speed=0.5 over=hi
stars 400 count=14 level=4 speed=0.3
plasma 1600 level=2 speed=0.5 over=iam
plasma 2958 level=2 speed=0.5 glitch=2 over=iam2 scroll=1 wait=300 tail=200
stars 400 count=14 level=4 speed=0.3
plasma 6125 level=4 over=name scroll=1 wait=300 tail=200
show gd 200 glitch=3
gradient 7458 length=44 speed=1 level=12 cut=1 over=built scroll=1 wait=300 tail=200
stars 9125 count=12 level=3 speed=0.2 over=typed scroll=1 wait=300 tail=200
show gh 170 glitch=3
stars 4958 count=10 speed=0.20 level=3 over=touch scroll=1 wait=300 tail=200
# what I am made of
moire 9125 width=5 level=3 over=cpu scroll=1 wait=300 tail=200
mandel 1400 from=3 to=7.2 level=9
checkwave 6958 cell=4 level=3 speed=1.32 over=ram scroll=1 wait=300 tail=200
gradient 6958 length=54 speed=1.21 level=4 over=bat scroll=1 wait=300 tail=200
show gw 190 glitch=3
wormhole 8125 squares=8 speed=1.03 twist=0.92 depth=16 curve=3 level=4 over=pins scroll=1 wait=300 tail=200
view gd 230 zoom=1,2.5 glitch=3
raster 5458 bars=2 level=6 speed=1.53 over=led scroll=1 wait=300 tail=200
view gh 200 zoom=2,1 angle=0,20 glitch=3
strobe full 1100 period=110 duty=0.5
plasma 550 level=9 speed=4 over=look
plasma 700 level=9 speed=4 over=atme glitch=1
# a hard short life
stars 4458 count=22 speed=0.71 level=4 over=old scroll=1 wait=300 tail=200
show gd 200 glitch=3
plasma 9792 level=4 speed=1.66 over=born scroll=1 wait=300 tail=200
show gh 170 glitch=3
plasma 8625 level=4 speed=1.86 glitch=1 over=sales scroll=1 wait=300 tail=200
show gw 190 glitch=3
plasma 11125 level=5 speed=2.05 glitch=1 over=hands scroll=1 wait=300 tail=200
view gd 230 zoom=1,2.5 glitch=3
wormhole 6292 squares=10 speed=1.82 twist=1.55 depth=16 curve=3 level=6 glitch=1 over=tore scroll=1 wait=300 tail=200
view gh 200 zoom=2,1 angle=0,20 glitch=3
show full 120
burst full 1100
stars 900 count=14 level=4 speed=0.3
stars 7792 count=33 speed=1.13 level=6 glitch=1 over=app scroll=1 wait=300 tail=200
show gd 200 glitch=3
moire 6958 width=4 level=6 glitch=1 over=wipe scroll=1 wait=300 tail=200
show gh 240 glitch=3
view gd 230 zoom=1,2.5 glitch=3
raster 5625 bars=3 level=7 speed=2.37 glitch=1 over=blue scroll=1 wait=300 tail=200
show gw 250 glitch=3
view gh 200 zoom=2,1 angle=0,20 glitch=3
gradient 8125 length=31 speed=3.82 level=8 glitch=1 over=games scroll=1 wait=300 tail=200
view gd 230 zoom=1,2.5 glitch=3
show gd 200 glitch=3
plasma 9625 level=7 speed=3.22 glitch=1 over=sleep scroll=1 wait=300 tail=200
view gh 260 zoom=2,1 angle=0,20 glitch=3
show gh 170 glitch=3
checkwave 7458 cell=3 level=7 speed=3.53 glitch=2 over=keys scroll=1 wait=300 tail=200
show gd 260 glitch=3
show gw 190 glitch=3
checkwave 8292 cell=3 level=7 speed=3.68 glitch=2 over=soul scroll=1 wait=300 tail=200
show gh 240 glitch=3
view gd 230 zoom=1,2.5 glitch=3
gradient 400 length=22 speed=4 level=8 over=p41
gradient 400 length=22 speed=4 level=8 over=p82
gradient 500 length=22 speed=6 level=12 over=p82 glitch=3
view c3pic 6425 zoom=1,1 from=-15,0 to=15,0 over=c3 scroll=1
show dot 2000
# what it was all for
wormhole 6292 squares=10 speed=2.87 twist=2.39 depth=16 curve=3 level=7 glitch=2 over=want scroll=1 wait=300 tail=200
show gw 250 glitch=3
view gh 200 zoom=2,1 angle=0,20 glitch=3
gradient 4625 length=20 speed=5.00 level=10 glitch=2 over=fps scroll=1 wait=300 tail=200
view gd 230 zoom=1,2.5 glitch=3
show gd 200 glitch=3
wormhole 800 squares=12 speed=3 twist=2 depth=18 curve=3 over=f76 glitch=1
cubes 800 count=4 size=2.6 bounces=3 spin=3 over=f76 glitch=1
mandel 800 from=3 to=7.2 level=9 over=f76 glitch=2
plasma 700 level=9 speed=5 over=f76 glitch=3
view chip 6758 zoom=1,1 from=-15,0 to=15,0 glitch=2 over=fry scroll=1
strobe full 900 period=70 duty=0.5
view gd 300 zoom=1,3 angle=0,60 glitch=3
strobe full 500 period=50 duty=0.5
show full 150
burst full 1600
dark 1800
stars 8792 count=10 level=3 speed=0.2 over=show scroll=1 wait=300 tail=200
stars 500 count=14 level=4 speed=0.3
stars 3625 count=10 level=3 speed=0.2 over=back scroll=1 wait=300 tail=200
stars 700 count=14 level=4 speed=0.3
stars 5292 count=6 level=2 speed=0.1 over=stop scroll=1 wait=300 tail=200
dark 1500
stop
