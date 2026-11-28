#include "kernel/boot/splash.hpp"

#include <string_view>

#include "kernel/debug/console.hpp"

namespace kernel::boot::splash {

namespace {

// jp2a of "Benjamin Netanyahu 2018.jpg", U.S. State Dept., public domain (Wikimedia Commons)
constexpr std::string_view BANNER = R"banner(
                              ....
                    ',;clodxkO0000Okxolc:'.
                 ,o0XKKKKKKXKKKKKKKKKKKKKK0x:.
              .;xK00000KKK0OOkkkkkOOO0000000Okc'
            ,oO000000OOkkkkkkOOOOOOOOOkkxkkOO0XKx;
          'xOOOOOOOkkkkO0KXXXNXXXKKKKK0000OO0KKKKXd
         .dOOkkkkkkkO0KXXNNNWWNXXKKKKKKKXK0O0KKKKK0c
         ckkkxdxkOOO0KKKXXXXXXKKKKKKKXXKKK00OOKK000O:
        ,xxxdoxkOOOO00KKKKKKKKKKKKKKKXKKK000OOO00OOO0;
       'dddddxxkkkkOO00000000000000000000000OOkkkkOOOO.
       lkxxddxxkkkkkkOO0O00OOOOOOOOOOO00000OOOOOkkOOOk.
       okxxdxxxxxkkxxxkkOOOOkkkkkOOOOO0000OOOOOOkkkkOk'
       dkxxxxdddxxkkkOOOOOOOOOOOO0000KKK000OOkkkkkkkOO;.
      .xkxdxxdddxxkkOO000KKKKK00KKKK0KK000000OOOkkOOOxdl;:
      .kkddxddxxkkkOOOOOOO00000000000OkxxkOOOOOOkkOOkodxoc
    .:cxkxxdddxkkxdddxxxxxxkkxxxxxxdolloddxdxOOOOO0Ododxox'
    ';;loxkxddxxdolcc;;;;ccodkxolc;;clodxxxkxxOOOO0Olcoxd0:
    .xldodOkxxxooolcc;::::;cdkkxoc;;;c;:;lodkOO00OOOdloxxK,
     OkolcdkxkxooccclllllclldO0OxdolooddddkO00000OOOxxxd0x
     xXdlccdxkkkkxddoollodxxx0KKOOkxdooodxkO0000OOOkk0OOK,
     ,K0ooodxkxkkkkxxxxkOkkxx0KK000000000KK000OOOOO0OkOOk
      ,KOoddkkkkkkOO00OOOkxxOKKK000O000KKKKK000OOOOOO0kx,
       ,0kxdkkkkkOOOOOkkxxxk0KKXXK0OxxkkO0000OOOOOOOc'
        .:cdkkxxxxxxxdlclxOOOOO00O00OdlldxxkkkkOOOOO;
           ;OxdddddolcclolclloooooooxxxolloxxkkkOOOOl
           .kxdoooolclloddolc;;;clxkOkkxdoldxkkkkOkkx
            lxdoodollooooooododddxkkkxxoodooxkkxkkk00
            ,0dddddxdollc;:::;cccccclllolodxxkxxkkkWO.
             xKxoddxxxxxdooddoollodxkkkkkxxxxxxxxkKWNc'.
             ,XNkoooxxxxxdollllloloodxkOOkxdddxxk0WWNk;;:::'
              l0dOoloxxxxxddooolooddxxkkOkkxxdxk0WWNNo;;cccodoc'
               :dKxolodkkOOkOOOOOOO0OOOOkxdddxkKWNNNO;;;;;;;ccdx
               .0KKkoloddxkkkkkkkkOOOkkxddddx0NWWNNKc;;;;;;;cccc
          .',::;KKKKOollooooooooooddddddddk0XNNNNNXl;;:;;;;;;;cc
     .',:;;;:;::OKKKKKkocccccccccllooodkOXNNNNXXXXo;;;;;;;;;;;;;
.',:;;;;;::::;::O0KKKKKKOocccllllllox0KXNNNNNNNNXx;;;;;;;;;;;;::
;;;;c;::;::::;:cOKKKKKKXXK0xdooddxOKXXNNNNNNNNNNO;;;;;;;;;;;;;;;
c;ccc;;;;::::::l0XKKKKXXX0o;oollcxKNNNNNNWWWWWNKc;;;;;;;;;;;;;;;
c;;;;:;;;:::;;:l0XXXXXXKdcc::::;;;:dXWWWWWWWWWNo;;;;;;;;;;;;;;;;
c;;;;;;;;;;;;;:lKXNNXX0xkkOc;;cc;::cokXWWWWWWNk;;;;;;;;;;;;;;;;;
;;;;;;;;;;;;;;:lKNNX0kOXXXXl:;c;;oO00OkkKWMWW0;;;;;;;;;;;;;;;;;;
;;;;;;;;;;;;;;;cKKKKXXXXXX0;cc;;lKNXXXKK0O0XNl;;;;;;;;;;;;;;;;;:
;;;;;;;;;;;;;::cOXNNNNNXXXl;ccc;cKNNXXXNNNX0d;;;;;;;;;;;;;;;;;::

)banner";

}  // namespace

void show()
{
    kernel::debug::console_write(BANNER.data(), BANNER.size());
}

}  // namespace kernel::boot::splash
