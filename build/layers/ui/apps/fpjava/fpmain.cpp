// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmain.cpp -- the Java runtime's E32Main: phehost's main(argc, argv) (javacall/phehost/midp/main.c, Phorepoc,
// GPL-2.0) with the process's command line split at spaces, in place of Open C's libcrt0, which this build has not.
// A first "-home <dir>" sets the Java home (fpposix.c's getenv("PHE_JAVA_HOME")) and is taken out.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>

extern "C" int main(int argc, char* argv[]);
extern "C" void fpj_set_java_home(const char* dir);

// the locale MIDP gets (microedition.locale): "he-IL" for a suite whose name or MIDlets' names have Hebrew letters,
// else "en-US" (2026-12-03). With he-IL phoneME's LCDUI lays out right to left: text, titles, lists and menus
// (SkinLoader.checkLocale). phehost asks for it through fpb_locale (java/phehost-patch.py, change 7)
// microedition.locale's value points here (java/midp-hebrew.py, properties_static_data.c)
extern "C" { char fpb_locale_buf[6] = { 'e', 'n', '-', 'U', 'S', 0 }; }
#define gLocale fpb_locale_buf
extern "C" const char* fpb_locale() { return gLocale; }
// the suite's name (midlets.txt's first line), for phehost's loading screen (java/phehost-patch.py, change 8)
static unsigned short gTitle[64] = { 0 };
extern "C" const unsigned short* fpb_title() { return gTitle; }

// <home>/../midlets.txt (UTF-16, fpinstall's): Hebrew in it -> he-IL
static void ChooseLocale(const char* aHome)
	{
	TFileName name;
	for (const char* p = aHome; *p && name.Length() < name.MaxLength() - 16; ++p)
		name.Append(*p == '/' ? TChar('\\') : TChar(TUint8(*p)));
	while (name.Length() && name[name.Length() - 1] == '\\')
		name.SetLength(name.Length() - 1);
	const TInt slash = name.LocateReverse('\\');
	if (slash < 0)
		return;
	name.SetLength(slash + 1);
	name.Append(_L("midlets.txt"));
	RFs fs;
	if (fs.Connect() != KErrNone)
		return;
	RFile f;
	TBuf8<512> buf;
	if (f.Open(fs, name, EFileRead | EFileShareReadersOnly) == KErrNone)
		{
		f.Read(buf);
		f.Close();
		}
	fs.Close();
	// the first line: the suite's name (UTF-16, perhaps after a byte order mark)
	for (TInt i = 0, n = 0; i + 1 < buf.Length() && n < 63; i += 2)
		{
		const TUint c = buf[i] | (buf[i + 1] << 8);
		if (c == 0xFEFF)
			continue;
		if (c == '\r' || c == '\n')
			break;
		gTitle[n++] = (unsigned short)c;
		gTitle[n] = 0;
		}
	for (TInt i = 0; i + 1 < buf.Length(); i += 2)
		{
		const TUint c = buf[i] | (buf[i + 1] << 8);
		if (c >= 0x05D0 && c <= 0x05EA)
			{
			const char he[6] = { 'h', 'e', '-', 'I', 'L', 0 };
			Mem::Copy(gLocale, he, 6);
			break;
			}
		}
	RDebug::Printf("fpjava: locale %s", gLocale);
	}

GLDEF_C TInt E32Main()
	{
	CTrapCleanup* cleanup = CTrapCleanup::New();
	const TInt n = User::CommandLineLength();
	HBufC* cmd = HBufC::New(n + 1);
	HBufC8* cmd8 = HBufC8::New(n + 1);
	char* argv[32];
	TInt argc = 0;
	argv[argc++] = const_cast<char*>("phemidp");
	if (cmd && cmd8)
		{
		TPtr c = cmd->Des();
		User::CommandLine(c);
		TPtr8 c8 = cmd8->Des();
		c8.Copy(c);							// Latin-1: the arguments are paths and names
		c8.Append(TChar(0));
		char* p = reinterpret_cast<char*>(const_cast<TUint8*>(c8.Ptr()));
		while (*p && argc < 31)
			{
			while (*p == ' ')
				*p++ = 0;
			if (!*p)
				break;
			argv[argc++] = p;
			while (*p && *p != ' ')
				++p;
			}
		}
	argv[argc] = 0;
	// "-home <dir>" first (fphome, for an installed MIDlet suite): the Java home, out of the arguments
	if (argc >= 3 && argv[1][0] == '-' && argv[1][1] == 'h' && argv[1][2] == 'o' && argv[1][3] == 'm' &&
			argv[1][4] == 'e' && argv[1][5] == 0)
		{
		fpj_set_java_home(argv[2]);
		RDebug::Printf("fpjava: Java home %s", argv[2]);
		ChooseLocale(argv[2]);
		for (TInt i = 3; i <= argc; ++i)
			argv[i - 2] = argv[i];
		argc -= 2;
		}
	RDebug::Printf("fpjava: main with %d arguments (tick %u ms)", argc, User::NTickCount());
	const TInt r = main(argc, argv);
	RDebug::Printf("fpjava: main returned %d", r);
	delete cmd;
	delete cmd8;
	delete cleanup;
	return r;
	}
