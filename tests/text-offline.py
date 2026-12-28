#!/usr/bin/python3
"""Smoke test for an isolated, booted DanaOS image. No network or writes."""
from pathlib import Path
import subprocess

if {p.name for p in Path('/sys/class/net').iterdir()} != {'lo'}:
    raise SystemExit("Run in the disconnected test VM.")
helper = '/usr/libexec/danaos/dana-translate'


def translate(direction, source, success=True):
    call = subprocess.run([helper, direction], input=source, capture_output=True,
                          timeout=90, text=True, encoding='utf-8')
    assert (call.returncode == 0) == success, direction
    assert not call.stderr
    return call.stdout


english = 'The weather is beautiful today.'
arabic = 'صباح الخير، كيف حالك اليوم؟'
result = translate('en_ar', english + '\n\nThis is my house.')
assert 'الطقس' in result and '\n\n' in result and 'منزلي' in result
reverse = translate('ar_en', arabic)
assert 'good morning' in reverse.lower() and 'how are you' in reverse.lower()
for direction, source in [('fr_ar', 'test'), ('en_ar', ' '), ('ar_en', 'أ' * 5001)]:
    assert not translate(direction, source, False)
print(result, reverse, sep='\n')
languages = subprocess.check_output(['tesseract', '--list-langs'], text=True).splitlines()
assert {'ara', 'eng'} <= set(languages)
locales = subprocess.check_output(['locale', '-a'], text=True).lower().splitlines()
for name in ['ar_sa', 'en_us', 'fr_fr', 'de_de', 'es_es']:
    assert name + '.utf8' in locales
print('PASS offline translation, line breaks, input validation, OCR data and locales')
