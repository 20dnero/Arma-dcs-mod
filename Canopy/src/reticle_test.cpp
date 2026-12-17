#include "pages.h"
#include "reticle.h"
#include <cstdlib>
#include <iostream>
#include <array>

using namespace canopy;
static void check(bool yes,const char* message){
    if(!yes){std::cerr<<message<<'\n';std::exit(1);}
}
int main(){
    std::array<uint8_t,128> buttons{};
    ReticleBinding b;
    b.learn();
    check(b.sample(buttons.data())==ReticleBinding::Event::None,"bind baseline");
    buttons[17]=0x80;
    check(b.sample(buttons.data())==ReticleBinding::Event::Bound && b.button==17,"learn requested button");
    check(b.sample(buttons.data())==ReticleBinding::Event::None,"held input does not trigger");
    buttons[17]=0;
    b.sample(buttons.data());
    buttons[8]=0x80;
    check(b.sample(buttons.data())==ReticleBinding::Event::None,"other button does not trigger");
    buttons[17]=0x80;
    check(b.sample(buttons.data())==ReticleBinding::Event::Press,"mapped input confirms");
    check(b.sample(buttons.data())==ReticleBinding::Event::None,"long press only confirms once");
    b.cancel();
    check(b.sample(buttons.data())==ReticleBinding::Event::None,"focus return with held button does not confirm");
    b.sample(nullptr);
    check(b.sample(buttons.data())==ReticleBinding::Event::None,"reconnect with held button does not confirm");
    buttons.fill(0);
    b.learn(); b.sample(buttons.data());
    buttons[2]=buttons[3]=0x80;
    check(b.sample(buttons.data())==ReticleBinding::Event::None && b.learning,"ambiguous button press ignored");
    buttons.fill(0); b.sample(buttons.data());
    buttons[127]=0x80;
    check(b.sample(buttons.data())==ReticleBinding::Event::Bound && b.button==127,"last DirectInput button");
    b.setButton(128); check(b.button==-1,"invalid saved binding rejected");

    ReticleFeedback r;
    check(!r.active && r.step(10)==0,"initial state");
    r.confirm(10);
    check(r.active && r.step(10)==0 && r.step(10.09)==6,"closing animation");
    r.confirm(10.1);
    check(r.step(10.19)==12,"repeat confirmation does not restart");
    r.clear();
    check(!r.active && r.step(11)==0,"clear resets reticle");

    Canvas c(512,512);
    TgpPage p;
    drawTgp(c,p);
    check(c.alpha(256,256)==0 && c.alpha(316,256)>.99f,"original open reticle");
    check(c.alpha(267,256)==0,"original gap");
    p.reticleConfirmed=true; p.reticleStep=12;
    drawTgp(c,p);
    check(c.alpha(267,256)>.99f && c.alpha(256,256)==0,"confirmed reticle closes inward");
    check(c.alpha(316,256)==0,"confirmed arms shortened");
    check(c.alpha(278,271)>.99f,"confirmed bracket appears");
    p.reticleConfirmed=false; p.reticleStep=0;
    drawTgp(c,p);
    check(c.alpha(267,256)==0 && c.alpha(316,256)>.99f,"restored original reticle");
    p.area=true; drawTgp(c,p);
    check(c.alpha(256-33,256+40)>.99f,"original AREA bracket retained");
    std::cout<<"Reticle tests passed\n";
}
