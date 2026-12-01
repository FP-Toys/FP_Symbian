/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* no_usif.h -- FP_Symbian ui layer: build the application architecture without USIF.
 *
 * The product variant (Symbian_OS_tb102sf.hrh) defines SYMBIAN_UNIVERSAL_INSTALL_FRAMEWORK, and with it apparc's
 * apgcli.h includes <usif/scr/appregentries.h> (the Software Component Registry of the Universal Software Install
 * Framework). USIF is in another package (mw.appinstall) that the ui layer does not have; apparc keeps its classic
 * path (application registration files, #ifndef SYMBIAN_UNIVERSAL_INSTALL_FRAMEWORK) for exactly this case.
 *
 * Passed with -include AFTER the variant header, to EVERY ui layer component (build/layers/ui/components_ui.py), so
 * that all of them agree on the layout of the apparc classes. */
#undef SYMBIAN_UNIVERSAL_INSTALL_FRAMEWORK
