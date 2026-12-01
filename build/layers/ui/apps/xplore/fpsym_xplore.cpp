// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsym_xplore.cpp -- what X-plore (apps/xplore/xplore.mmp) would take from the two files left out of our build,
// Socket.cpp (the network) and BtSend.cpp (sending by Bluetooth or infrared): nothing is there, and the answers
// say so, in place of link stubs that panic. The menu asks CanSendByBt/CanSendByIr when it is built.
#include "Main.h"
#include "FileBrowser.h"
#include "BtSend.h"
#include <Socket.h>

bool C_client_file_mgr::C_obex_file_send::CanSendByBt(){
   return false;
}

bool C_client_file_mgr::C_obex_file_send::CanSendByIr(){
   return false;
}

bool C_client_file_send::SetMode(const C_vector<Cstr_w>&, C_client_file_mgr::C_obex_file_send::E_TRANSFER){
   return false;
}

C_internet_connection *CreateConnection(C_socket_notify*, int, int, int){
   return NULL;
}

void C_internet_connection::EnumAccessPoints(C_vector<S_access_point> &aps, C_application_base*){
   aps.clear();
}
