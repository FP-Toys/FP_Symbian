// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmain.cpp -- the Java runtime's E32Main: phehost's main(argc, argv) (javacall/phehost/midp/main.c, Phorepoc,
// GPL-2.0) with the process's command line split at spaces, in place of Open C's libcrt0, which this build has not.
// A first "-home <dir>" sets the Java home (fpposix.c's getenv("PHE_JAVA_HOME")) and is taken out.
#include <e32base.h>
#include <e32debug.h>

extern "C" int main(int argc, char* argv[]);
extern "C" void fpj_set_java_home(const char* dir);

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
		for (TInt i = 3; i <= argc; ++i)
			argv[i - 2] = argv[i];
		argc -= 2;
		}
	RDebug::Printf("fpjava: main with %d arguments", argc);
	const TInt r = main(argc, argv);
	RDebug::Printf("fpjava: main returned %d", r);
	delete cmd;
	delete cmd8;
	delete cleanup;
	return r;
	}
