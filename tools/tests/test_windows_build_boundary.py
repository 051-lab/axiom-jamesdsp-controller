import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('qualification', ROOT / 'tools/qualify_windows_adoption.py')
q = importlib.util.module_from_spec(spec)
spec.loader.exec_module(q)

class WindowsBuildBoundaryTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.core = Path(self.temp.name)
        self.files = [self.core / 'cpthread.c', self.core / 'jdsp/engine.c', self.core / 'jdsp/Effects/eel2/nseel-compiler.c']
        for p in self.files: p.parent.mkdir(parents=True,exist_ok=True);p.write_text('int fixture;')
        self.commands = [{'directory':str(self.core),'file':str(p),'arguments':['cl.exe','/fp:strict','/c',str(p)]} for p in self.files]

    def test_exact_qualified_pin_required(self):
        q.check_core_pin('4cfbcb0dadfece8613618ab6719ca255eb70a992')
        for bad in ('', '8e2f9615381c1c152d5e932bff590691aa8a3b35'):
            with self.assertRaises(ValueError):q.check_core_pin(bad)

    def test_single_interpreter_strict_sources_pass(self):
        self.assertEqual(len(q.check_compile_commands(self.commands,self.core)),3)

    def test_unsafe_and_probe_flags_rejected_even_after_strict(self):
        for flag in ('/fp:fast','/fp:precise','/fp:contract','-ffinite-math-only','-ffp-contract=fast','-ffp-model=fast','-ffast-math','/DJDSP_TEST_HOOKS','/DJDSP_ANDROID_TEST_PROBES=0'):
            self.commands[0]['arguments'].append(flag)
            with self.subTest(flag=flag), self.assertRaises(ValueError):q.check_compile_commands(self.commands,self.core)
            self.commands[0]['arguments'].pop()

    def test_duplicate_or_missing_interpreter_rejected(self):
        for commands in (self.commands+self.commands[-1:],self.commands[:-1]):
            with self.assertRaises(ValueError):q.check_compile_commands(commands,self.core)
        self.commands[0]['arguments'].remove('/fp:strict')
        with self.assertRaises(ValueError):q.check_compile_commands(self.commands,self.core)

    def test_auxiliary_test_source_must_be_explicit_and_unique(self):
        extra = self.core/'packed_pcm_test.c'; extra.write_text('int main(void){return 0;}')
        entry = {'file':str(extra),'arguments':['cl.exe','/fp:strict','/c',str(extra)]}
        with self.assertRaises(ValueError):q.check_compile_commands(self.commands+[entry],self.core)
        q.check_compile_commands(self.commands+[entry],self.core,[extra])
        for commands in (self.commands,self.commands+[entry,entry]):
            with self.assertRaises(ValueError):q.check_compile_commands(commands,self.core,[extra])

    def test_owned_output_hook_and_single_host_sink_required(self):
        sink=self.core/'WindowsLiveprogOutput.cpp';sink.write_text('void sink(){}')
        self.commands.append({'directory':str(self.core),'file':str(sink),'arguments':['cl.exe','/fp:strict','/c',str(sink)]})
        for entry in self.commands:entry['arguments'].append('/DCUSTOM_CMD')
        q.check_output_boundary(self.commands,sink)
        for entry in self.commands:entry['arguments'][-1]='-DCUSTOM_CMD'
        q.check_output_boundary(self.commands,sink)
        self.commands[0]['arguments'].append('-UCUSTOM_CMD')
        with self.assertRaises(ValueError):q.check_output_boundary(self.commands,sink)
        self.commands[0]['arguments'].pop()
        for entry in self.commands:entry['arguments'][-1]='/DCUSTOM_CMD'
        self.commands[0]['arguments'].remove('/DCUSTOM_CMD')
        with self.assertRaises(ValueError):q.check_output_boundary(self.commands,sink)
        self.commands[0]['arguments'].append('/DCUSTOM_CMD')
        for commands in (self.commands[:-1],self.commands+[self.commands[-1]]):
            with self.assertRaises(ValueError):q.check_output_boundary(commands,sink)

    def test_ordinary_probe_symbol_rejected(self):
        with self.assertRaises(ValueError):q.check_symbols('External | LiveProgRuntimeSetRevisionForTests')
        q.check_symbols('External | LiveProgRuntimeCreate')

if __name__ == '__main__': unittest.main()
