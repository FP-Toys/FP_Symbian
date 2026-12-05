// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsymb.cpp -- the Symbian half of FP_Symbian's small POSIX layer for the Java runtime (fpposix.c is the other).
//
// Why (2026-11-30, J2ME): the Java runtime is phoneME (CLDC-HI with its C interpreter, MIDP 2.1) with Phorepoc's
// javacall port (Phorepoc/phejrt, GPL-2.0), which is written for a POSIX C library (pthreads, open/stat/opendir,
// clock_gettime). Symbian's own (Open C: libc.dll, libpthread.dll) is not in this build. fpposix.c implements the few
// calls the runtime makes, against Open C's headers (the same structures as the code that calls them); the work is
// done here, with the native API, behind plain C functions (fpb_*). Linked into the runtime's EXE, not a DLL.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <hal.h>

extern "C" {

// ---- debug output ----
void fpb_debug(const char* aText, int aLength)
	{
	const TPtrC8 t(reinterpret_cast<const TUint8*>(aText), aLength);
	RDebug::Printf("%S", &t);
	}

// ---- mutexes and condition variables ----
struct TFpbMutex
	{
	RMutex iMutex;
	};

void* fpb_mutex_create()
	{
	TFpbMutex* m = new TFpbMutex;
	if (m && m->iMutex.CreateLocal() != KErrNone)
		{
		delete m;
		m = NULL;
		}
	return m;
	}

void fpb_mutex_lock(void* aM)		{ static_cast<TFpbMutex*>(aM)->iMutex.Wait(); }
void fpb_mutex_unlock(void* aM)		{ static_cast<TFpbMutex*>(aM)->iMutex.Signal(); }

void fpb_mutex_destroy(void* aM)
	{
	TFpbMutex* m = static_cast<TFpbMutex*>(aM);
	m->iMutex.Close();
	delete m;
	}

void* fpb_cond_create()
	{
	RCondVar* c = new RCondVar;
	if (c && c->CreateLocal() != KErrNone)
		{
		delete c;
		c = NULL;
		}
	return c;
	}

// aTimeoutUs < 0: no time limit. 0 or KErrTimedOut (-33)
int fpb_cond_wait(void* aC, void* aM, long long aTimeoutUs)
	{
	RCondVar& c = *static_cast<RCondVar*>(aC);
	RMutex& m = static_cast<TFpbMutex*>(aM)->iMutex;
	if (aTimeoutUs < 0)
		return c.Wait(m);
	if (aTimeoutUs > 0x7FFFFFFF)
		aTimeoutUs = 0x7FFFFFFF;
	return c.TimedWait(m, aTimeoutUs > 0 ? TInt(aTimeoutUs) : 1);
	}

void fpb_cond_signal(void* aC)		{ static_cast<RCondVar*>(aC)->Signal(); }
void fpb_cond_broadcast(void* aC)	{ static_cast<RCondVar*>(aC)->Broadcast(); }

void fpb_cond_destroy(void* aC)
	{
	RCondVar* c = static_cast<RCondVar*>(aC);
	c->Close();
	delete c;
	}

// ---- threads: the creator's heap, a cleanup stack of its own ----
struct TFpbThread
	{
	void* (*iFn)(void*);
	void* iArg;
	void* iResult;
	RThread iThread;
	TRequestStatus iExit;
	TBool iDetached;
	};

static TInt ThreadMain(TAny* aT)
	{
	TFpbThread* t = static_cast<TFpbThread*>(aT);
	CTrapCleanup* cleanup = CTrapCleanup::New();
	t->iResult = t->iFn(t->iArg);
	delete cleanup;
	return KErrNone;
	}

static TInt TheThreadCount;

// -> the thread's handle (0: failed)
unsigned int fpb_thread_create(void* (*aFn)(void*), void* aArg, int aStack)
	{
	TFpbThread* t = new TFpbThread;
	if (!t)
		return 0;
	t->iFn = aFn;
	t->iArg = aArg;
	t->iResult = NULL;
	t->iDetached = EFalse;
	TBuf<24> name;
	name.Format(_L("fpjava%d"), ++TheThreadCount);
	if (aStack < 0x4000)
		aStack = 0x10000;
	if (t->iThread.Create(name, ThreadMain, aStack, &User::Heap(), t) != KErrNone)
		{
		delete t;
		return 0;
		}
	t->iThread.Logon(t->iExit);
	t->iThread.Resume();
	return reinterpret_cast<unsigned int>(t);
	}

int fpb_thread_join(unsigned int aT, void** aResult)
	{
	TFpbThread* t = reinterpret_cast<TFpbThread*>(aT);
	User::WaitForRequest(t->iExit);
	if (aResult)
		*aResult = t->iResult;
	t->iThread.Close();
	delete t;
	return 0;
	}

int fpb_thread_detach(unsigned int aT)
	{
	reinterpret_cast<TFpbThread*>(aT)->iDetached = ETrue;		// kept: a few objects for the runtime's life
	return 0;
	}

unsigned int fpb_thread_self()
	{
	return TUint(RThread().Id());
	}

// ---- time ----
// UTC microseconds since 1970
long long fpb_time_us()
	{
	TTime now;
	now.UniversalTime();
	const TTime epoch(_L("19700000:000000.000000"));
	return now.MicroSecondsFrom(epoch).Int64();
	}

// a monotonic microsecond count
long long fpb_monotonic_us()
	{
	static TInt period = 0;
	if (!period)
		{
		TInt p;
		HAL::Get(HAL::ENanoTickPeriod, p);
		period = p > 0 ? p : 1000;
		}
	return (long long)User::NTickCount() * period;
	}

void fpb_sleep_us(long long aUs)
	{
	if (aUs <= 0)
		{
		User::After(0);
		return;
		}
	while (aUs > 0)
		{
		const TInt step = aUs > 0x7FFFFFFF ? 0x7FFFFFFF : TInt(aUs);
		User::AfterHighRes(step);
		aUs -= step;
		}
	}

// ---- files: one session per thread is not needed; one shared session, made sharable ----
static RFs TheFs;
static TBool TheFsOpen;

static RFs& Fs()
	{
	if (!TheFsOpen)
		{
		if (TheFs.Connect() == KErrNone)
			{
			TheFs.ShareAuto();
			TheFsOpen = ETrue;
			}
		}
	return TheFs;
	}

// a POSIX path (UTF-8, '/') -> a Symbian name: "/x/y" -> "c:\x\y" (the runtime's files are on C:), "e:/x" -> "e:\x"
static void ToName(const char* aPath, TFileName& aName)
	{
	aName.Zero();
	const TPtrC8 p(reinterpret_cast<const TUint8*>(aPath));
	if (p.Length() >= 2 && p[1] == ':')
		;
	else
		aName.Append(_L("c:"));
	for (TInt i = 0; i < p.Length() && aName.Length() < aName.MaxLength(); ++i)
		aName.Append(p[i] == '/' ? TChar('\\') : TChar(p[i]));
	}

// A file: its RFile and, for one opened to read only, its whole contents in memory (2026-12-03). The VM reads a jar
// in pieces of about 260 bytes, again and again: opening a MIDlet of 860 KB on the phone read 3.3 MB in some 13000
// reads from the memory card, 1.5 ms each, and took 20 s before its first frame. A file of up to KMaxCached bytes is
// read once, in one call, and served from memory after that (a jar only); a larger one, or one the memory is short
// for, is read from the file as before
const TInt KMaxCached = 4 * 1024 * 1024;

struct TFpbFile
	{
	RFile iFile;
	TUint8* iData;		// the contents, or NULL
	TInt iSize;
	};

// aMode: 0 read, 1 write, 2 read and write; aCreate, aTruncate: as O_CREAT, O_TRUNC. -> a file handle or 0
void* fpb_file_open(const char* aPath, int aMode, int aCreate, int aTruncate, int* aError)
	{
	TFileName name;
	ToName(aPath, name);
	TUint mode = (aMode == 0 ? EFileRead : EFileWrite) | EFileShareAny;
	TFpbFile* f = new TFpbFile;
	if (!f)
		{
		*aError = KErrNoMemory;
		return NULL;
		}
	f->iData = NULL;
	f->iSize = 0;
	TInt r;
	if (aTruncate && aCreate)
		r = f->iFile.Replace(Fs(), name, mode);
	else
		{
		r = f->iFile.Open(Fs(), name, mode);
		if (r == KErrNotFound && aCreate)
			r = f->iFile.Create(Fs(), name, mode);
		if (r == KErrNone && aTruncate)
			r = f->iFile.SetSize(0);
		}
	if (r == KErrPathNotFound && aCreate)
		{
		Fs().MkDirAll(name);
		r = f->iFile.Replace(Fs(), name, mode);
		}
	if (r != KErrNone)
		{
		delete f;
		*aError = r;
		return NULL;
		}
	// only a jar (a suite's classes and resources, never written while open; a record store can be)
	if (aMode == 0 && TParsePtrC(name).Ext().CompareF(_L(".jar")) == 0 &&
		f->iFile.Size(f->iSize) == KErrNone && f->iSize > 0 && f->iSize <= KMaxCached)
		{
		f->iData = static_cast<TUint8*>(User::Alloc(f->iSize));
		if (f->iData)
			{
			TPtr8 d(f->iData, 0, f->iSize);
			const TUint32 t0 = User::NTickCount();
			if (f->iFile.Read(0, d, f->iSize) != KErrNone || d.Length() != f->iSize)
				{
				User::Free(f->iData);
				f->iData = NULL;
				}
			else if (f->iSize >= 64 * 1024)
				RDebug::Print(_L("fpjava: %S in memory, %d bytes in %u ms"), &name, f->iSize, User::NTickCount() - t0);
			}
		}
	return f;
	}

int fpb_file_read(void* aF, void* aBuf, int aLength, long long* aPos)
	{
	TFpbFile* f = static_cast<TFpbFile*>(aF);
	if (f->iData)
		{
		const TInt at = TInt(*aPos);
		if (at < 0 || aLength < 0)
			return KErrArgument;
		const TInt n = at >= f->iSize ? 0 : Min(aLength, f->iSize - at);
		if (n > 0)
			Mem::Copy(aBuf, f->iData + at, n);
		*aPos += n;
		return n;
		}
	TPtr8 d(static_cast<TUint8*>(aBuf), 0, aLength);
	const TInt r = f->iFile.Read(TInt(*aPos), d, aLength);
	if (r != KErrNone)
		return r;
	*aPos += d.Length();
	return d.Length();
	}

int fpb_file_write(void* aF, const void* aBuf, int aLength, long long* aPos)
	{
	const TPtrC8 d(static_cast<const TUint8*>(aBuf), aLength);
	const TInt r = static_cast<TFpbFile*>(aF)->iFile.Write(TInt(*aPos), d);
	if (r != KErrNone)
		return r;
	*aPos += aLength;
	return aLength;
	}

long long fpb_file_size(void* aF)
	{
	TFpbFile* f = static_cast<TFpbFile*>(aF);
	if (f->iData)
		return f->iSize;
	TInt size = 0;
	if (f->iFile.Size(size) != KErrNone)
		return -1;
	return size;
	}

int fpb_file_truncate(void* aF, long long aSize)	{ return static_cast<TFpbFile*>(aF)->iFile.SetSize(TInt(aSize)); }
int fpb_file_flush(void* aF)						{ return static_cast<TFpbFile*>(aF)->iFile.Flush(); }

void fpb_file_close(void* aF)
	{
	TFpbFile* f = static_cast<TFpbFile*>(aF);
	f->iFile.Close();
	User::Free(f->iData);
	delete f;
	}

// -> 0 (and *aDir, *aSize, *aMtime: seconds since 1970) or a Symbian error
int fpb_stat(const char* aPath, int* aDir, long long* aSize, long long* aMtime)
	{
	TFileName name;
	ToName(aPath, name);
	while (name.Length() > 3 && name[name.Length() - 1] == '\\')
		name.SetLength(name.Length() - 1);
	TEntry e;
	TInt r;
	if (name.Length() <= 3)			// "c:\" itself
		{
		*aDir = 1;
		*aSize = 0;
		*aMtime = 0;
		return KErrNone;
		}
	r = Fs().Entry(name, e);
	if (r != KErrNone)
		return r;
	*aDir = e.IsDir() ? 1 : 0;
	*aSize = e.iSize;
	const TTime epoch(_L("19700000:000000.000000"));
	*aMtime = e.iModified.MicroSecondsFrom(epoch).Int64() / 1000000;
	return KErrNone;
	}

int fpb_unlink(const char* aPath)
	{
	TFileName name;
	ToName(aPath, name);
	return Fs().Delete(name);
	}

int fpb_rename(const char* aOld, const char* aNew)
	{
	TFileName from, to;
	ToName(aOld, from);
	ToName(aNew, to);
	Fs().Delete(to);
	return Fs().Rename(from, to);
	}

int fpb_mkdir(const char* aPath)
	{
	TFileName name;
	ToName(aPath, name);
	if (name.Length() && name[name.Length() - 1] != '\\')
		name.Append('\\');
	return Fs().MkDir(name);
	}

// free bytes on the path's drive (-1: unknown)
long long fpb_free(const char* aPath)
	{
	TFileName name;
	ToName(aPath, name);
	TInt drive;
	if (RFs::CharToDrive(name[0], drive) != KErrNone)
		return -1;
	TVolumeInfo v;
	if (Fs().Volume(v, drive) != KErrNone)
		return -1;
	return v.iFree;
	}

// ---- directories: the whole listing at open ----
struct TFpbDir
	{
	CDir* iList;
	TInt iNext;
	};

void* fpb_dir_open(const char* aPath)
	{
	TFileName name;
	ToName(aPath, name);
	if (name.Length() && name[name.Length() - 1] != '\\')
		name.Append('\\');
	name.Append('*');
	CDir* list = NULL;
	if (Fs().GetDir(name, KEntryAttNormal | KEntryAttDir | KEntryAttHidden, ESortByName, list) != KErrNone)
		return NULL;
	TFpbDir* d = new TFpbDir;
	if (!d)
		{
		delete list;
		return NULL;
		}
	d->iList = list;
	d->iNext = 0;
	return d;
	}

// the next name, as UTF-8 (Latin-1 for now) into aName; 0: none left
int fpb_dir_next(void* aD, char* aName, int aMax, int* aDir)
	{
	TFpbDir* d = static_cast<TFpbDir*>(aD);
	if (d->iNext >= d->iList->Count())
		return 0;
	const TEntry& e = (*d->iList)[d->iNext++];
	TInt n = 0;
	for (; n < e.iName.Length() && n < aMax - 1; ++n)
		aName[n] = char(e.iName[n]);
	aName[n] = 0;
	*aDir = e.IsDir() ? 1 : 0;
	return 1;
	}

void fpb_dir_close(void* aD)
	{
	TFpbDir* d = static_cast<TFpbDir*>(aD);
	delete d->iList;
	delete d;
	}

// ---- memory: the process heap (the runtime's malloc) ----
void* fpb_alloc(unsigned int aSize)				{ return User::Alloc(aSize ? aSize : 1); }
void* fpb_realloc(void* aP, unsigned int aSize)	{ return User::ReAlloc(aP, aSize ? aSize : 1); }
void fpb_free_mem(void* aP)						{ User::Free(aP); }

void fpb_abort()
	{
	RDebug::Printf("fpjava: abort");
	User::Panic(_L("FPJAVA"), 0);
	}

} // extern "C"
