import json
import pathlib
import sqlite3
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
NATIVE = sys.argv.pop(1)
WORDS = [dict(id=i + 1, reading="すみれけんしょう" + c, word="菫試験" + c, posIndex=i, posScore=-2000 + i)
         for i, c in enumerate("あいうえおかきくけこさし")]
WORDS += [dict(reading="#", word="＃", posIndex=9, posScore=-32768),
          dict(reading="すみれ", word='菫🌸"\\', posIndex=0, posScore=32767)]


class DictionaryTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        (self.root / "fixture").touch()
        self.source = self.root / "入力.txt"
        self.export = self.root / "user_dictionary_backup.txt"
        self.tsv = self.root / "SumireIME/android-user-dictionary.tsv"

    def invoke(self, mode, words=None, error=False):
        if words is not None:
            self.source.write_text(json.dumps(words), encoding="utf-8-sig")
        result = subprocess.run([NATIVE, self.root, mode, ROOT / "dictionaries/mozc"], capture_output=True)
        self.assertEqual(result.returncode, 10 if error else 0, result.stderr)
        return result.stdout.decode()

    def test_history_and_pairs(self):
        db=self.root/"room.db"
        pairs=[(71,'駅','まえ','前',4,1710000000123),(72,'駅','','後',3,1710000000999)]
        with sqlite3.connect(db) as con:
            con.executescript("""
            PRAGMA user_version=56;
            CREATE TABLE clicked_symbol_history(id INTEGER PRIMARY KEY,mode TEXT,symbol TEXT,timestamp INTEGER);
            INSERT INTO clicked_symbol_history VALUES(1,'EMOJI','🐈',111);
            CREATE TABLE clipboard_history(id INTEGER PRIMARY KEY,itemType TEXT,preview TEXT,contentPath TEXT,timestamp INTEGER,isPinned INTEGER);
            INSERT INTO clipboard_history VALUES(1,'TEXT','本文','/files/clipboard_one.txt',11,1);
            INSERT INTO clipboard_history VALUES(2,'IMAGE','画像','/files/clipboard_img.png',22,0);
            CREATE TABLE gemma_prompt_template(id INTEGER PRIMARY KEY,title TEXT,prompt TEXT,isEnabled INTEGER,sortOrder INTEGER,createdAt INTEGER,updatedAt INTEGER,inputModality TEXT,taskKind TEXT,outputMode TEXT,outputLanguage TEXT,candidateCount INTEGER,showInActionMenu INTEGER,isBuiltIn INTEGER,builtInKey TEXT);
            INSERT INTO gemma_prompt_template VALUES(8,'要約','短く',1,2,100,200,'TEXT','CUSTOM','SINGLE_TEXT','AUTO',1,1,0,NULL);
            CREATE TABLE learn_bigram_table(id INTEGER PRIMARY KEY,prevOut TEXT,nextInput TEXT,nextOut TEXT,usageCount INTEGER,lastUsedAt INTEGER);
            CREATE TABLE learn_table(id INTEGER PRIMARY KEY,input TEXT,out TEXT,score INTEGER);
            CREATE TABLE learn_event_seq_meta(id INTEGER PRIMARY KEY,lastEventSeq INTEGER);
            """)
            con.executemany("INSERT INTO learn_bigram_table VALUES(?,?,?,?,?,?)",pairs)
        con.close()
        text="本文\n2行目".encode()
        png=b"\x89PNG\r\n\x1a\nfixture"
        (self.root/"clipboard_one.txt").write_bytes(text)
        (self.root/"clipboard_img.png").write_bytes(png)
        src=self.root/"SumireIME"
        dest=self.root/"out"
        subprocess.run([sys.executable,ROOT/"scripts/android-data-import.py","--db",db,
                        "--clipboard-files",self.root,"--output",src],check=True)
        self.invoke("history")
        (src/"android-migration-source.json").unlink()
        subprocess.run([sys.executable,ROOT/"scripts/android-data-export.py","--source",src,
                        "--template-db",db,"--output",dest],check=True)
        self.assertEqual((dest/"clipboard-files/clipboard_one.txt").read_bytes(),text)
        self.assertEqual((dest/"clipboard-files/clipboard_img.png").read_bytes(),png)
        with sqlite3.connect(dest/"android-room-migrated.db") as con:
            self.assertEqual(con.execute("SELECT * FROM learn_bigram_table ORDER BY id").fetchall(),pairs)
            self.assertEqual(con.execute("SELECT isEnabled,taskKind FROM gemma_prompt_template").fetchone(),(0,"CUSTOM"))
            self.assertEqual(con.execute("SELECT isPinned FROM clipboard_history WHERE id=1").fetchone(),(0,))
            self.assertEqual(con.execute("SELECT COUNT(*) FROM clicked_symbol_history").fetchone(),(2,))
        con.close()

    def test_roundtrip(self):
        self.assertEqual(self.invoke("keep", WORDS), "14 0 0 14 0")
        original = self.tsv.read_bytes()
        self.invoke("convert")
        self.assertEqual(self.invoke("export"), "14")
        self.assertEqual(json.loads(self.export.read_bytes()), [dict(row, id=0) for row in WORDS])
        projected = self.root / "from-script"
        subprocess.run([sys.executable, ROOT / "scripts/android-data-import.py",
                        "--user", self.export, "--output", projected], check=True)
        self.assertEqual((projected / self.tsv.name).read_bytes(), original)
        self.tsv.unlink()
        self.source.write_bytes(self.export.read_bytes())
        self.assertEqual(self.invoke("keep"), "14 0 0 14 0")
        self.assertEqual(self.tsv.read_bytes(), original)
        self.assertEqual(self.invoke("update"), "0 14 0 0 0")
        self.assertFalse(list(self.tsv.parent.glob("*.bak")))

    def test_conflict_and_backup(self):
        self.invoke("keep", WORDS[:2])
        original = self.tsv.read_bytes().replace(b"\n", b"\r\n").rstrip() + b"\r\n# note"
        self.tsv.write_bytes(original)
        changed = [dict(WORDS[0], posIndex=4, posScore=8), WORDS[1], dict(WORDS[0], word="別の表記")]
        self.assertEqual(self.invoke("cancel", changed), "1 1 1 0 0")
        self.assertEqual(self.tsv.read_bytes(), original)
        self.assertEqual(self.invoke("keep"), "1 1 1 1 0")
        before = self.tsv.read_bytes()
        self.assertTrue(before.startswith(original + b"\n"))
        self.assertEqual(self.invoke("update"), "0 2 1 0 1")
        self.assertIn(b"\r\n# note\n", self.tsv.read_bytes())
        self.assertCountEqual([p.read_bytes() for p in self.tsv.parent.glob("*.bak")], [original, before])
        self.invoke("export")
        self.assertEqual(json.loads(self.export.read_bytes()), [dict(row, id=0) for row in changed])
        current = self.tsv.read_bytes()
        self.invoke("changed", WORDS[2:3], error=True)
        self.assertEqual(self.tsv.read_bytes(), current + b"# modified\r\n")

    def test_locked_files(self):
        self.invoke("keep", WORDS[:1])
        original = self.tsv.read_bytes()
        with (self.tsv.parent / "learning-v2.lock").open("rb"):
            self.invoke("keep", WORDS, error=True)
        self.assertEqual(self.tsv.read_bytes(), original)
        self.assertFalse(list(self.tsv.parent.glob("*.bak")))
        self.export.write_bytes(b"saved")
        with self.export.open("rb"):
            self.invoke("export", error=True)
        self.assertEqual(self.export.read_bytes(), b"saved")
        self.assertFalse(list(self.root.glob(".sumire-*.tmp")))
        with self.tsv.open("rb"):
            self.invoke("keep", WORDS, error=True)
        self.assertEqual(self.tsv.read_bytes(), original)
        self.assertFalse(list(self.tsv.parent.glob(".sumire-*.tmp")))

    def test_reject_without_writing(self):
        self.invoke("export", error=True)
        self.invoke("keep", WORDS[:1])
        original = self.tsv.read_bytes()
        for invalid in [[], {}, [None], [WORDS[1], WORDS[1]], [dict(WORDS[0], posIndex=12)],
                        [dict(WORDS[0], word="😀" * 129)], [dict(WORDS[0], reading="あ" * 129)],
                        [dict(WORDS[0], reading="\t")], [dict(WORDS[0], word="\0")],
                        [dict(WORDS[0], word="")], [dict(WORDS[0], word=12)], [{"word": "猫"}]]:
            self.invoke("update", invalid, error=True)
        for score in (True, 0.5, 32768, -32769, 2**64 - 1):
            self.invoke("update", [dict(WORDS[1], posScore=score)], error=True)
        for invalid in [b'[{', b'[\xff]', b'[{}]', b'[[[]]]', json.dumps(WORDS).encode() + b'\0',
                        json.dumps(WORDS).replace('"posIndex": 0', '"posIndex": 3,"posIndex": 0').encode()]:
            self.source.write_bytes(invalid)
            self.invoke("update", error=True)
        self.assertEqual(self.tsv.read_bytes(), original)
        self.assertFalse(list(self.tsv.parent.glob("*.bak")))
        self.export.write_bytes(b"original")
        for tail in [b"bad\n", b"x\t21\t21\t4\ty\n", b"x\t1\t12\t4\ty\n", original.splitlines(True)[1]]:
            self.tsv.write_bytes(original + tail)
            self.invoke("keep", WORDS, error=True)
            self.invoke("export", error=True)
            self.assertEqual(self.tsv.read_bytes(), original + tail)
            self.assertEqual(self.export.read_bytes(), b"original")


class Templates(unittest.TestCase):
    setUp = DictionaryTests.setUp
    invoke = DictionaryTests.invoke

    def test_templates(self):
        templates = [dict(id=i, reading="れい", word="例"+str(i), posIndex=2, posScore=10 if i > 2 else -10)
                     for i in range(1, 11)]
        templates[-1].update(word="  例文\n🌸\t ", posScore=1)
        self.assertEqual(self.invoke("templates", templates[::-1]), "10 0")
        exported = self.root / "user_template_backup.txt"
        self.assertEqual(json.loads(exported.read_bytes()), templates)
        self.assertFalse(self.tsv.exists())
        self.invoke("match")
        self.invoke("templates", templates)
        self.assertEqual(self.invoke("templates", [dict(templates[0], posScore=7)]), "0 1")
        original = exported.read_bytes()
        for bad in [templates[:1]*2, [dict(templates[0], reading="")], [dict(templates[0], word="a\0b")]]:
            self.invoke("templates", bad, error=True)
            self.assertEqual(original, exported.read_bytes())

    def test_room(self):
        db = self.root / "fixture.db"
        con = sqlite3.connect(db)
        con.executescript("PRAGMA user_version=56; CREATE TABLE user_template(id INTEGER PRIMARY KEY, reading TEXT, word TEXT, posIndex INT, posScore INT);")
        row = (17, "てすと", "1\n2\t🌸 ", 1, 4000)
        con.execute("INSERT INTO user_template VALUES(?,?,?,?,?)", row)
        con.commit()
        con.close()
        for source, arg in ((db, "--db"), (self.root / "out-db/user_template_backup.txt", "--templates")):
            dest = self.root / arg[2:]
            out = self.root / ("out-" + arg[2:])
            subprocess.run([sys.executable, ROOT / "scripts/android-data-import.py", arg, source, "--output", dest], check=True)
            self.assertEqual(json.loads((dest / "android-templates.json").read_bytes())[0]["word"], row[2])
            subprocess.run([sys.executable, ROOT / "scripts/android-data-export.py", "--source", dest,
                            "--template-db", db, "--output", out], check=True)
            con = sqlite3.connect(out / "android-room-migrated.db")
            self.assertEqual(con.execute("SELECT * FROM user_template").fetchall(), [row])
            con.close()

if __name__ == "__main__":
    unittest.main(verbosity=2)
