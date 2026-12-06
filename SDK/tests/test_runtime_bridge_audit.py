# Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com
"""Fault injection for missing exports, included emitters and macro dependencies."""
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from AuditRuntimeBridge import audit, HEADERS


class RuntimeBridgeAuditTest(unittest.TestCase):
    def setUp(self):
        self.repository = Path(__file__).resolve().parents[2]
        logs = self.repository / "build/logs/runtime-bridge-audit-tests"
        logs.mkdir(parents=True, exist_ok=True)
        self.temporary = tempfile.TemporaryDirectory(dir=logs)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        for name in (*HEADERS, "Translator/HTNRuntimeBridge.h", "Translator/HTNCCodeGenerator.cpp"):
            self.copy(name)
        for path in (self.repository / "HTNFramework/src/Translator").glob("*.inl"):
            self.copy("Translator/" + path.name)

    def copy(self, name):
        target = self.root / "HTNFramework/src" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(self.repository / "HTNFramework/src" / name, target)

    def test_current_table_covers_emitters_and_macro_callbacks(self):
        required = audit(self.root)
        self.assertTrue({"HTNAtomList_Clear", "HTNGeneratedEventDebug_SelectionCandidate",
                         "HTNGeneratedEventDebug_NearOperands", "HTNGeneratedProfiling_ProfileBegin"} <= required)
        self.assertNotIn("HTNBuiltin_TryNear", required)  # static inline, no DLL import

    def test_removing_any_previously_missing_export_is_rejected(self):
        path = self.root / "HTNFramework/src/Translator/HTNRuntimeBridge.h"
        original = path.read_text()
        for name in ("HTNAtomList_Clear", "HTNAtom_SetInt", "HTNAtom_SetFloat",
                     "HTNGeneratedEventDebug_SelectionCandidate", "HTNGeneratedEventDebug_NearOperands"):
            with self.subTest(name=name):
                path.write_text("\n".join(line for line in original.splitlines() if ", " + name + "," not in line))
                with self.assertRaisesRegex(ValueError, name):
                    audit(self.root)
        path.write_text(original)

    def test_inline_helper_dependency_requires_no_extra_export(self):
        header = self.root / "HTNFramework/src/Core/HTNAtomC.h"
        header.write_text(header.read_text() + "\nstatic inline int HTNTestInline(const HTNAtom* atom) { return HTNAtom_IsBound(atom); }\n")
        emitter = self.root / "HTNFramework/src/Translator/HTNConditionContinuation.inl"
        emitter.write_text(emitter.read_text() + '\nW.Out << "HTNTestInline(value);";\n')
        required = audit(self.root)
        self.assertNotIn("HTNTestInline", required)
        self.assertIn("HTNAtom_IsBound", required)

    def test_new_unclassified_macro_is_rejected_instead_of_ignored(self):
        path = self.root / "HTNFramework/src/Translator/HTNConditionContinuation.inl"
        path.write_text(path.read_text() + '\nW.Out << "HTN_NEW_RUNTIME_MACRO(context);";\n')
        with self.assertRaisesRegex(ValueError, "HTN_NEW_RUNTIME_MACRO"):
            audit(self.root)


if __name__ == "__main__":
    unittest.main()
