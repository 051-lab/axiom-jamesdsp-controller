#!/usr/bin/env python3
"""Windows shared-core build boundary checks; no audio or installation actions."""
from collections import Counter
import os
from pathlib import Path
import re
import shlex
import subprocess

QUALIFIED_CORE = '4cfbcb0dadfece8613618ab6719ca255eb70a992'

def check_core_pin(revision):
    if revision != QUALIFIED_CORE:
        raise ValueError('core is not the qualified candidate')

def native_path(value):
    text = str(value)
    if os.name != 'nt' and re.match(r'^[A-Za-z]:[\\/]', text):
        return Path('/mnt/' + text[0].lower() + '/' + text[3:].replace('\\', '/'))
    return Path(text)

def check_compile_commands(commands, core_root, auxiliary_sources=()):
    core = Path(core_root).resolve()
    expected = {p.resolve() for p in (core/'jdsp').rglob('*.c')
                if not str(p).replace('\\','/').endswith('/eel2/cpthread.c')}
    expected.add((core/'cpthread.c').resolve())
    auxiliaries = {Path(p).resolve() for p in auxiliary_sources}
    seen_auxiliaries = set()
    actual = []
    for entry in commands:
        args = entry.get('arguments') or shlex.split(entry['command'], posix=False)
        tokens = [a.strip('"').lower() for a in args]
        if any(a.startswith('@') for a in tokens):
            raise ValueError('uninspected response file')
        if '/fp:strict' not in tokens:
            raise ValueError('strict Windows FP model missing')
        for a in tokens:
            if (a in ('/fp:fast','/fp:precise','/fp:contract','-ffinite-math-only','-ffast-math','-ofast','-fno-honor-nans','-fno-honor-infinities')
                    or a.startswith('-ffp-model=')
                    or (a.startswith('-ffp-contract=') and a != '-ffp-contract=off')
                    or a.startswith(('/djdsp_test_hooks','/djdsp_android_test_probes','-djdsp_test_hooks','-djdsp_android_test_probes'))):
                raise ValueError('unsafe/test-only Windows compilation')
        source = native_path(entry['file'])
        if not source.is_absolute():source=native_path(entry['directory'])/source
        source=source.resolve()
        if not source.is_file():raise ValueError('compiled source missing')
        if source in auxiliaries:
            if source in seen_auxiliaries:raise ValueError('duplicate auxiliary test source')
            seen_auxiliaries.add(source)
            continue
        if source.suffix.lower()=='.c':
            if source not in expected:raise ValueError('non-shared or duplicate interpreter source')
            actual.append(source)
    if seen_auxiliaries != auxiliaries:raise ValueError('missing auxiliary test source')
    counts=Counter(actual)
    if not expected or set(actual)!=expected or any(n!=1 for n in counts.values()):
        raise ValueError('shared compiled source inventory mismatch or duplicate')
    if sum(p.name=='nseel-compiler.c' for p in actual)!=1:
        raise ValueError('exactly one shared interpreter required')
    return sorted(str(p) for p in actual)

def check_output_boundary(commands, sink_source):
    sink=Path(sink_source).resolve()
    found=0
    for entry in commands:
        source=native_path(entry['file'])
        if not source.is_absolute():source=native_path(entry['directory'])/source
        source=source.resolve()
        args=entry.get('arguments') or shlex.split(entry['command'],posix=False)
        tokens=[a.strip('"').lower() for a in args]
        if source==sink:found+=1
        enabled=False
        for token in tokens:
            if token in ('/dcustom_cmd','-dcustom_cmd') or token.startswith(('/dcustom_cmd=','-dcustom_cmd=')):enabled=True
            if token in ('/ucustom_cmd','-ucustom_cmd'):enabled=False
        if source.suffix.lower()=='.c' and not enabled:
            raise ValueError('shared EEL output hook missing')
    if found!=1:raise ValueError('exactly one owned Windows output sink required')

def check_symbols(symbols):
    if re.search(r'ForTests|JDSP_TEST_HOOKS|StateProbe_|JDSP_ANDROID_TEST_PROBES',symbols):
        raise ValueError('test-only symbol in ordinary Windows binary')

def main():
    import argparse
    import hashlib
    import json
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--core-checkout',type=Path,required=True)
    parser.add_argument('--compile-commands',type=Path,required=True)
    parser.add_argument('--symbols',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    checkout=args.core_checkout.resolve()
    revision=subprocess.check_output(['git','-C',str(checkout),'rev-parse','HEAD'],text=True).strip()
    check_core_pin(revision)
    if subprocess.check_output(['git','-C',str(checkout),'status','--porcelain'],text=True).strip():
        raise ValueError('shared checkout is dirty')
    core=checkout/'Main/libjamesdsp/jni/jamesdsp'
    auxiliary=checkout/'tests/native/packed_pcm_test.c'
    commands=json.loads(args.compile_commands.read_text(encoding='utf-8-sig'))
    sources=check_compile_commands(commands,core,[auxiliary])
    sink=Path(__file__).resolve().parents[1]/'JamesDSP-Windows/src/WindowsLiveprogOutput.cpp'
    check_output_boundary(commands,sink)
    symbol_text=args.symbols.read_text(errors='strict')
    check_symbols(symbol_text)
    if 'writeCircularStringBuf' not in symbol_text:raise ValueError('owned output callback not linked')
    def proof(path):
        return {'path':str(path),'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
    report={'coreRevision':revision,'strictFp':True,'interpreterCount':1,
        'ordinarySymbolsChecked':proof(args.symbols),
        'compileCommands':proof(args.compile_commands),
        'sources':[proof(Path(p)) for p in sources],
        'auxiliaryTestSource':proof(auxiliary),
        'ownedOutputSource':proof(sink),'customOutputHook':True}
    if args.output.exists():raise ValueError('refusing to overwrite qualification evidence')
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(f'Windows boundary PASS: {len(sources)} shared C sources, one interpreter, strict FP, ordinary symbols')

if __name__=='__main__':main()
