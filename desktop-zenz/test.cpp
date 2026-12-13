#include "DesktopZenz.h"
#include <iostream>
int main(){auto p=desktop_zenz::prompt_for_test("left","right","reading"); if(p!=u8"\uEE02left\uEE07right\uEE00reading\uEE01")return 1; if(!desktop_zenz::generate("","","test").empty())return 2; std::cout<<"prompt and unavailable model checks passed\n";}
