// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// tacticon_fpsym.cpp -- a stand-in tacticon.dll: tactile icons (short vibration patterns) on a phone without them.
//
// Why (2026-12-04, docs/ui-roadmap.md step 1.5): Avkon links the tacticon client, and every PIN code query
// (CAknQueryControl, EPinLayout) plays one, unguarded. The real client talks to the tacticon server, which needs the
// haptics stack this build does not have, and without a library of its own the call was a link stub, a panic in the
// application that asked for the PIN. Here the server is "not there": Connect says KErrNotSupported (Avkon then plays
// nothing), tacticons are off, and every other request does nothing. Exports: the real library's .def
// (tacticonserver/client/eabi/tacticonu.def), through components_ui.py's "def" entry.
#include <tacticon.h>

EXPORT_C RTacticon::RTacticon()
	{
	}

EXPORT_C TInt RTacticon::Connect()
	{
	return KErrNotSupported;
	}

EXPORT_C void RTacticon::Close()
	{
	RSessionBase::Close();
	}

EXPORT_C void RTacticon::PlayTacticon(TTacticonType /*aTacticonType*/)
	{
	}

EXPORT_C void RTacticon::StopTacticon()
	{
	}

EXPORT_C TInt RTacticon::EnableTacticons(TBool /*aEnabled*/)
	{
	return KErrNotSupported;
	}

EXPORT_C TBool RTacticon::TacticonsEnabled()
	{
	return EFalse;
	}
