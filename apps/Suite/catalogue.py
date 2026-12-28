"""Regenerate desktop files and scalable Dana icons from entries.tsv."""
import pathlib,colorsys
root=pathlib.Path(__file__).resolve().parent
paths={
'chat':'M10 12H54V42H30L17 53V42H10Z M20 22H44M20 31H36',
'video':'M9 16H38V48H9Z M38 26L54 17V47L38 38',
'phone':'M20 9H44V55H20Z M28 47H36M30 16H34',
'person':'M21 22a11 11 0 1 0 22 0a11 11 0 1 0 -22 0M12 52Q13 36 32 36T52 52',
'pin':'M32 55Q13 34 15 24A17 17 0 0 1 49 24Q50 35 32 55M26 25a6 6 0 1 0 12 0a6 6 0 1 0 -12 0',
'wave':'M10 29V35M19 20V44M28 10V54M37 24V40M46 15V49M55 28V36',
'date':'M12 15H52V52H12Z M21 10V20M43 10V20 M12 26H52M24 36H27M36 36H39M24 44H27',
'check':'M11 31L26 46L53 17',
'pen':'M11 53L15 40L44 11L53 20L24 49Z M38 17L47 26M15 40L24 49',
'book':'M32 18Q24 12 10 14V46Q24 44 32 50Q40 44 54 46V14Q40 12 32 18V50',
'note':'M13 12H51V37L36 52H13Z M36 52V37H51M21 23H42M21 31H32',
'math':'M12 19H28M20 11V27 M37 19H52M14 39L26 51M14 51L26 39M37 41H52M37 49H52',
'time':'M11 32A21 21 0 1 0 53 32A21 21 0 1 0 11 32 M32 18V32L42 38',
'sun':'M20 32A12 12 0 1 0 44 32A12 12 0 1 0 20 32M32 8V13M32 51V56M8 32H13M51 32H56M15 15L19 19M45 45L49 49M15 49L19 45M45 19L49 15',
'graph':'M12 11V52H53 M17 42L27 29L37 35L52 13',
'lock':'M14 27H50V52H14Z M21 27V21A11 11 0 0 1 43 21V27M32 37V43',
'play':'M20 12V52L51 32Z',
'music':'M25 44V17L48 12V40M25 44a7 6 0 1 1 -14 0a7 6 0 1 1 14 0M48 40a7 6 0 1 1 -14 0a7 6 0 1 1 14 0',
'image':'M10 13H54V51H10Z M11 45L25 30L37 43L46 34L53 42M39 24a3 3 0 1 0 6 0a3 3 0 1 0 -6 0',
'disc':'M11 32A21 21 0 1 0 53 32A21 21 0 1 0 11 32 M26 32a6 6 0 1 0 12 0a6 6 0 1 0 -12 0',
'code':'M13 17L28 32L13 47M33 47H51','list':'M13 17H17M26 17H51M13 32H17M26 32H51M13 47H17M26 47H51',
'screen':'M10 14H54V43H10Z M32 43V51M23 51H41','folder':'M9 17H26L32 22H55V49H9Z',
'print':'M19 25V11H45V25M18 43H10V25H54V43H46M19 36H45V53H19Z',
'font':'M12 50L28 12L44 50M18 37H38M46 37Q57 31 54 49Q44 53 46 45Q47 42 54 42',
'bt':'M16 19L45 44L31 54V10L45 20L16 45',
'color':'M14 50L19 38L43 14L50 21L26 45Z M33 15L49 31'}
for folder in ('desktop','icons'):(root/folder).mkdir(exist_ok=True)
for line in (root/'entries.tsv').read_text().splitlines():
 n,key,en,ar,cat,symbol=line.split('\t')
 name='org.danaos.'+key
 (root/'desktop'/(name+'.desktop')).write_text(f'''[Desktop Entry]
Type=Application
Name={en}
Name[ar]={ar}
Icon={name}
Exec=dana-suite {key}{" %f" if key=="player" else ""}
{"MimeType=video/mp4;video/webm;video/x-matroska;video/quicktime;audio/mpeg;audio/flac;audio/x-wav;audio/ogg;" if key=="player" else ""}
Categories={cat};
Terminal=false
StartupNotify=true
'''.replace('\n\nCategories=', '\nCategories='))
 def color(s,v):return '#%02x%02x%02x'%tuple(int(x*255) for x in colorsys.hsv_to_rgb((int(n)*.613)%1,s,v))
 (root/'icons'/(name+'.svg')).write_text(f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="128" height="128">
<defs><linearGradient id="bg" x2=".24" y2="1"><stop stop-color="{color(.62,.91)}"/><stop offset="1" stop-color="{color(.91,.47)}"/></linearGradient></defs>
<rect x="2" y="2" width="60" height="60" rx="17" fill="url(#bg)"/>
<path d="M5 44Q18 34 32 44T59 44" fill="none" stroke="#fff" stroke-opacity=".10" stroke-width="10"/>
<path d="{paths[symbol]}" fill="none" stroke="#fff" stroke-width="3.8" stroke-linejoin="round" stroke-linecap="round"/></svg>
''')
