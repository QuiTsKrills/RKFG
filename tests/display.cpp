#include "display.hpp"
#include <cassert>
int main(){
    rkfg::FlipSample s;
    assert(s.add(0,200)<0);
    assert(s.add(1,230)==30);
    assert(s.add(2,290)==60);
    assert(s.add(3,410)==120);
    assert(s.add(4,410)<0);
    assert(s.add(5,10)<0);
    assert(s.add(6,999)<0);
    assert(s.add(10,1099)<0);
}
