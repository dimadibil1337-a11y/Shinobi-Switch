// Pre-main native Switch launcher. No game assets or SDL ownership.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <sys/stat.h>
#ifdef __SWITCH__
#include <switch.h>
#endif
namespace shinobi_launcher {
#ifndef SHINOBI_LAUNCHER_WIDE
#define SHINOBI_LAUNCHER_WIDE 1
#endif
#ifndef SHINOBI_LAUNCHER_VULKAN
#define SHINOBI_LAUNCHER_VULKAN 0
#endif
constexpr int W=1280,H=720,NRENDER=SHINOBI_LAUNCHER_VULKAN?3:2;
struct Config{int renderer=0,aspect=0,pacing=0,fg=0,vkfg=0,vu=0,pad=0;};
const char* render[]={"DEKO3D","OPENGL","VULKAN"};
const char* device[]={"deko","ogl","vulkan"};
const char* aspects[]={"4:3","16:9"};
const char* paceNames[]={"STANDARD","FIFO 60 HZ","PACED 60 HZ","UNCAPPED"};
const char* paceEnv[]={"legacy","fifo","paced","uncapped"};
const char* fgNames[]={"OFF","2X ANCHORED","ALL FIELDS","SOURCE ONLY"};
const char* fgEnv[]={"off","anchored","all","source"};
const char* vuNames[]={"AOT COMPILED","INTERPRETER","GPU BATCH P17"};
const char* vuEnv[]={"1","0","gpu"};
const char* padNames[]={"PS2 POSITIONS","NINTENDO A CONFIRM"};
const char* padEnv[]={"ps2","nintendo"};
int wrap(int v,int n){return ((v%n)+n)%n;}
void sanitize(Config& c){
 c.renderer=c.renderer>=0&&c.renderer<NRENDER?c.renderer:0;
 c.aspect=SHINOBI_LAUNCHER_WIDE&&c.aspect==1?1:0;
 c.pacing=c.pacing>=0&&c.pacing<4?c.pacing:0;
 c.fg=c.fg>=0&&c.fg<4?c.fg:0;c.vkfg=c.vkfg==1||c.vkfg==3?c.vkfg:0;c.vu=c.vu>=0&&c.vu<3?c.vu:0;c.pad=c.pad==1?1:0;
}
void change(Config& c,int row,int d){switch(row){case 0:c.renderer=wrap(c.renderer+d,NRENDER);break;case 1:if(SHINOBI_LAUNCHER_WIDE)c.aspect=wrap(c.aspect+d,2);break;case 2:c.pacing=wrap(c.pacing+d,4);break;case 3:if(c.renderer==0)c.fg=wrap(c.fg+d,4);else if(c.renderer==2){c.vkfg=wrap(c.vkfg+d,4);if(c.vkfg==2)c.vkfg=wrap(c.vkfg+d,4);}break;case 4:c.vu=wrap(c.vu+d,3);break;case 5:c.pad=wrap(c.pad+d,2);break;}sanitize(c);}
void parse(Config& c,char* line){
 auto nl=std::strpbrk(line,"\r\n");if(nl)*nl=0;
 auto sep=std::strchr(line,'=');if(!sep)return;*sep++=0;
 auto find=[&](const char*const* v,int n,int& out){for(int i=0;i<n;i++)if(!strcmp(sep,v[i]))out=i;};
 if(!strcmp(line,"renderer"))find(render,NRENDER,c.renderer);
 if(!strcmp(line,"aspect"))find(aspects,2,c.aspect);
 if(!strcmp(line,"pacing"))find(paceEnv,4,c.pacing);
 if(!strcmp(line,"framegen"))find(fgEnv,4,c.fg);
 if(!strcmp(line,"vulkan_framegen"))find(fgEnv,4,c.vkfg);
 if(!strcmp(line,"vu"))find(vuEnv,3,c.vu);
 if(!strcmp(line,"pad_layout"))find(padEnv,2,c.pad);
}
Config load(const char* path){Config c;if(auto f=fopen(path,"rb")){char line[128];unsigned n=0;while(n++<32&&fgets(line,sizeof(line),f)){if(strchr(line,'\n')||feof(f))parse(c,line);else{int k;while((k=fgetc(f))!=EOF&&k!='\n'){} }}fclose(f);}sanitize(c);return c;}
bool save(const char* path,const Config& c){
 char tmp[320];int n=snprintf(tmp,sizeof(tmp),"%s.tmp",path);if(n<0||n>=int(sizeof(tmp)))return false;
 FILE*f=fopen(tmp,"wb");if(!f)return false;
 int w=fprintf(f,"# Shinobi launcher; legacy markers are unchanged\nrenderer=%s\naspect=%s\npacing=%s\nframegen=%s\nvulkan_framegen=%s\nvu=%s\npad_layout=%s\n",render[c.renderer],aspects[c.aspect],paceEnv[c.pacing],fgEnv[c.fg],fgEnv[c.vkfg],vuEnv[c.vu],padEnv[c.pad]);
 int fl=fflush(f),cl=fclose(f);if(w<0||fl||cl){remove(tmp);return false;}
 if(rename(tmp,path)==0)return true;
 // FAT may refuse replacement: keep reversible backup instead of deleting old config.
 char bak[320];n=snprintf(bak,sizeof(bak),"%s.bak",path);if(n<0||n>=int(sizeof(bak))){remove(tmp);return false;}
 if(auto q=fopen(bak,"rb")){fclose(q);remove(tmp);return false;}
 if(rename(path,bak)!=0){remove(tmp);return false;}
 if(rename(tmp,path)!=0){rename(bak,path);remove(tmp);return false;}remove(bak);return true;
}
constexpr uint32_t color(unsigned r,unsigned g,unsigned b){return 0xff000000u|(b<<16)|(g<<8)|r;}
// Original 5x7 display font, uppercase ASCII. No external assets.
struct G{char c;uint8_t r[7];};
constexpr G glyph[]={
 {'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},{'C',{14,17,16,16,16,17,14}},{'D',{30,17,17,17,17,17,30}},
 {'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},{'G',{14,17,16,23,17,17,15}},{'H',{17,17,17,31,17,17,17}},
 {'I',{14,4,4,4,4,4,14}},{'J',{7,2,2,2,18,18,12}},{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
 {'M',{17,27,21,21,17,17,17}},{'N',{17,25,21,19,17,17,17}},{'O',{14,17,17,17,17,17,14}},{'P',{30,17,17,30,16,16,16}},
 {'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},{'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},
 {'U',{17,17,17,17,17,17,14}},{'V',{17,17,17,17,17,10,4}},{'W',{17,17,17,21,21,27,17}},{'X',{17,17,10,4,10,17,17}},
 {'Y',{17,17,10,4,4,4,4}},{'Z',{31,1,2,4,8,16,31}},
 {'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},{'2',{14,17,1,2,4,8,31}},{'3',{30,1,1,14,1,1,30}},
 {'4',{2,6,10,18,31,2,2}},{'5',{31,16,16,30,1,1,30}},{'6',{14,16,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},
 {'8',{14,17,17,14,17,17,14}},{'9',{14,17,17,15,1,1,14}}, {':',{0,4,4,0,4,4,0}}, {'-',{0,0,0,14,0,0,0}},
 {'/',{1,2,2,4,8,8,16}},{'.',{0,0,0,0,0,12,12}},{'+',{0,4,4,31,4,4,0}},{'<',{1,2,4,8,4,2,1}},
 {'>',{16,8,4,2,4,8,16}},{'!',{4,4,4,4,4,0,4}},{' ',{0,0,0,0,0,0,0}}
};
struct Canvas{uint32_t*p;int stride;
 void rect(int x,int y,int w,int h,uint32_t k){int x0=std::max(0,x),y0=std::max(0,y),x1=std::min(W,x+w),y1=std::min(H,y+h);if(x0>=x1||y0>=y1)return;for(int i=y0;i<y1;i++)std::fill(p+i*stride+x0,p+i*stride+x1,k);}
 void text(int x,int y,const char*s,int z,uint32_t k){for(;*s;s++,x+=6*z){const uint8_t*r=nullptr;for(auto&g:glyph)if(g.c==*s){r=g.r;break;}if(!r)continue;for(int i=0;i<7;i++)for(int j=0;j<5;j++)if(r[i]&(1u<<(4-j)))rect(x+j*z,y+i*z,z,z,k);}}
};
void draw(Canvas c,const Config&o,int row,bool assets,bool software,bool warn,bool vkShaders=true){
 const auto white=color(240,242,246),muted=color(151,162,178),red=color(240,51,69),pink=color(255,116,129),panel=color(25,32,44),border=color(45,54,70);
 for(int y=0;y<H;y++)c.rect(0,y,W,1,color(12+y*6/H,16+y*9/H,23+y*15/H));
 for(int i=0;i<120;i++)c.rect(0,i,36+i/2,1,color(159+i/3,29+i/4,43+i/5));
 c.rect(80,39,8,70,red);c.text(105,36,"SHINOBI",8,white);c.text(109,103,"NATIVE SWITCH PORT / LAUNCH SETTINGS",2,muted);
 c.rect(930,42,270,37,panel);c.text(950,54,"NINTENDO SWITCH",2,muted);c.rect(80,143,1120,2,border);
 const char* labels[]={"RENDERER","ASPECT RATIO","PRESENTATION","FRAME GENERATION","VU1 ENGINE","CONTROLLER LAYOUT"};
 const char* vals[]={render[o.renderer],aspects[o.aspect],paceNames[o.pacing],o.renderer==2?(o.vkfg==1?"GPU MOTION":fgNames[o.vkfg]):o.renderer==0?fgNames[o.fg]:"UNAVAILABLE",vuNames[o.vu],padNames[o.pad]};
 for(int i=0;i<6;i++){int y=166+i*69;bool selected=i==row;c.rect(80,y,720,61,selected?color(47,33,43):panel);c.rect(80,y,720,1,selected?red:border);c.rect(80,y+60,720,1,selected?red:border);if(selected)c.rect(80,y,5,61,red);c.text(104,y+10,labels[i],2,selected?pink:muted);c.text(104,y+32,vals[i],3,white);if(selected){c.rect(690,y+14,38,40,color(71,43,55));c.text(704,y+24,"<",3,pink);c.rect(742,y+14,38,40,color(71,43,55));c.text(755,y+24,">",3,pink);}}
 c.rect(826,166,374,396,panel);c.rect(826,166,374,3,red);c.text(848,191,"DETAILS",2,pink);
 switch(row){
 case 0:c.text(848,236,render[o.renderer],4,white);c.text(848,289,o.renderer==0?"NATIVE SWITCH GPU.":o.renderer==2?"NVK / EXPERIMENTAL.":"ALTERNATIVE RENDERER.",2,muted);c.text(848,320,o.renderer==0?"RECOMMENDED DEFAULT.":"PERFORMANCE MAY VARY.",2,muted);break;
 case 1:c.text(848,236,"4:3 / 16:9",4,white);c.text(848,289,"4:3 ORIGINAL PS2.",2,muted);c.text(848,320,SHINOBI_LAUNCHER_WIDE?"16:9 WIDESCREEN.":"WIDE NOT AVAILABLE.",2,muted);break;
 case 2:c.text(848,236,"VSYNC",4,white);c.text(848,289,"CHANGES PRESENTATION.",2,muted);c.text(848,320,"NOT GAME LOGIC SPEED.",2,muted);break;
 case 3:c.text(848,236,"FRAMEGEN",4,white);c.text(848,289,"ADDS DISPLAY FRAMES.",2,muted);c.text(848,320,o.renderer==2?"GPU MOTION / BETA.":o.renderer==0?"DEKO3D GPU MOTION.":"UNAVAILABLE ON GL.",2,muted);c.text(848,348,"NOT REAL GAME FPS.",2,muted);break;
 case 4:c.text(848,236,"VU1 / AOT",4,white);c.text(848,289,"AOT NATIVE CODE.",2,muted);c.text(848,320,"GPU BATCH P17 BETA.",2,muted);c.text(848,348,"VULKAN / FRAMEGEN OFF",2,muted);break;
 case 5:c.text(848,236,"CONTROLLER",3,white);c.text(848,278,o.pad?"A - CROSS / CONFIRM":"B - CROSS / CONFIRM",2,muted);c.text(848,308,o.pad?"B - CIRCLE / BACK":"A - CIRCLE / BACK",2,muted);c.text(848,338,"Y - SQUARE / X - TRIANGLE",2,muted);c.text(848,368,"GAME BUTTONS SWAP TOO.",2,muted);break;
 }
 c.rect(848,410,330,1,border);c.text(848,429,(o.renderer==2&&!vkShaders)?"VULKAN SHADERS MISSING":assets?"GAME DATA READY":"GAME DATA MISSING",2,assets&&(o.renderer!=2||vkShaders)?color(101,220,168):pink);c.text(848,457,(o.renderer==2&&!vkShaders)?"COPY VULKAN RESOURCES.":assets?"SAVE DATA UNCHANGED":"CHECK FILES FOLDER.",2,muted);
 if(software)c.text(848,502,"SOFTWARE-GS MARKER ACTIVE",2,pink);else c.text(848,502,"X - LEGACY MARKERS",2,muted);
 c.rect(80,593,1120,2,border);c.rect(80,618,280,62,assets&&(o.renderer!=2||vkShaders)?red:color(80,44,48));c.text(103,638,"A  PLAY",3,white);
 c.text(392,630,"B EXIT",2,muted);c.text(392,654,"Y RESET",2,muted);c.text(630,630,"STICK / D-PAD",2,muted);c.text(630,654,"< > CHANGE",2,muted);
 c.text(930,630,warn?"SAVE ERROR":"SETTINGS SAVED",2,warn?pink:muted);c.text(930,654,"ON LAUNCH",2,muted);
}
#ifdef __SWITCH__
constexpr const char* cfg="sdmc:/switch/Shinobi/launcher.ini";
bool exists(const char* p){struct stat st{};return stat(p,&st)==0;}
bool apply(const Config& c){
 // Existing main retains its software-gs marker override. X legacy launch
 // does not modify any variables, so all legacy markers remain usable.
 const char* renderer="pcsx2";
 return setenv("PS2X_RENDERER",renderer,1)==0&&
 setenv("PS2X_SWITCH_GS_DEVICE",device[c.renderer],1)==0&&
 setenv("PS2X_WIDESCREEN",aspects[c.aspect],1)==0&&
 setenv("PS2X_SWITCH_ASPECT",aspects[c.aspect],1)==0&&
 setenv("PS2X_SWITCH_PACING",paceEnv[c.pacing],1)==0&&
 setenv("PS2X_SWITCH_FRAMEGEN",c.renderer==2?fgEnv[c.vkfg]:c.renderer==0?fgEnv[c.fg]:"off",1)==0&&
 setenv("PS2X_VU1_COMPILED",c.vu==1?"0":"1",1)==0&&
 setenv("PS2X_VU1_GPU",c.vu==2?"1":"0",1)==0&&
 setenv("PS2X_SWITCH_PAD_LAYOUT",padEnv[c.pad],1)==0;
}
enum class Action{Exit,Launch,Legacy};
bool explicitElf(int argc,char**argv){
 if(argc<2||!argv[1]||!*argv[1])return false;
 const char* name=std::strrchr(argv[1],'/');name=name?name+1:argv[1];
 // hbmenu may pass unrelated arguments; existing main treats argv[1]
 // unconditionally as the ELF. Only forward a genuine readable PS2 ELF.
 if(std::strncmp(name,"SLUS_",5)!=0&&std::strncmp(name,"SLES_",5)!=0&&std::strncmp(name,"SLPS_",5)!=0)return false;
 FILE*f=std::fopen(argv[1],"rb");if(!f)return false;
 uint8_t magic[4]{};bool ok=std::fread(magic,1,4,f)==4&&magic[0]==0x7f&&magic[1]=='E'&&magic[2]=='L'&&magic[3]=='F';std::fclose(f);return ok;
}
Action menu(int argc,char**argv){
 Config c=load(cfg);int row=0;bool warn=false;
 bool assets=(exists("sdmc:/switch/Shinobi/files/SLUS_204.59")||explicitElf(argc,argv))&&exists("sdmc:/switch/Shinobi/files/ROFSSMP.CVM");
 const bool software=exists("sdmc:/switch/Shinobi/software-gs");
 const char* vkRequired[]={
 "sdmc:/switch/Shinobi/resources/shaders/vulkan/tfx.glsl","sdmc:/switch/Shinobi/resources/shaders/vulkan/present.glsl",
 "sdmc:/switch/Shinobi/resources/shaders/vulkan/convert.glsl","sdmc:/switch/Shinobi/resources/shaders/vulkan/interlace.glsl",
 "sdmc:/switch/Shinobi/resources/shaders/vulkan/merge.glsl","sdmc:/switch/Shinobi/resources/shaders/vulkan/shadeboost.glsl",
 "sdmc:/switch/Shinobi/resources/shaders/vulkan/cas.glsl","sdmc:/switch/Shinobi/resources/shaders/vulkan/imgui.glsl",
 "sdmc:/switch/Shinobi/resources/shaders/common/fxaa.fx","sdmc:/switch/Shinobi/resources/shaders/common/ffx_a.h","sdmc:/switch/Shinobi/resources/shaders/common/ffx_cas.h"};
 bool vkShaders=true;for(auto* path:vkRequired)vkShaders=vkShaders&&exists(path);
 Framebuffer fb{};
 Result rc=framebufferCreate(&fb,nwindowGetDefault(),W,H,PIXEL_FORMAT_RGBA_8888,2);
 if(R_FAILED(rc)){fprintf(stderr,"launcher framebuffer create failed %x\n",rc);return Action::Legacy;}
 if(R_FAILED(framebufferMakeLinear(&fb))){framebufferClose(&fb);return Action::Legacy;}
 PadState pad{};padConfigureInput(1,HidNpadStyleSet_NpadFullCtrl);padInitializeDefault(&pad);
 Action act=Action::Exit;bool dirty=true;
 // Ignore buttons held at app startup until the first release.
 auto menuHeld=[&](){uint64_t held=padGetButtons(&pad);const auto a=padGetStickPos(&pad,0);
   if(a.x>20000)held|=HidNpadButton_Right;
   if(a.x<-20000)held|=HidNpadButton_Left;
   if(a.y>20000)held|=HidNpadButton_Up;
   if(a.y<-20000)held|=HidNpadButton_Down;
   return held;};
 padUpdate(&pad);uint64_t old=menuHeld();
 while(appletMainLoop()){
  padUpdate(&pad);uint64_t held=menuHeld(),pressed=held&~old;old=held;
  if(pressed&HidNpadButton_B){act=Action::Exit;break;}
  if(pressed&HidNpadButton_X){if(assets){act=Action::Legacy;break;}dirty=true;}
  if(pressed&(HidNpadButton_A|HidNpadButton_Plus)){if(assets&&(c.renderer!=2||vkShaders)){warn=!save(cfg,c);if(apply(c)){act=Action::Launch;break;}warn=true;}dirty=true;}
  if(pressed&HidNpadButton_Y){c={};sanitize(c);dirty=true;}
  if(pressed&HidNpadButton_Up){row=wrap(row-1,6);dirty=true;}
  if(pressed&HidNpadButton_Down){row=wrap(row+1,6);dirty=true;}
  if(pressed&HidNpadButton_Left){change(c,row,-1);dirty=true;}
  if(pressed&HidNpadButton_Right){change(c,row,1);dirty=true;}
  if(dirty){u32 stride=0;auto*p=static_cast<uint32_t*>(framebufferBegin(&fb,&stride));if(p&&stride>=W*4u)draw({p,int(stride/4u)},c,row,assets,software,warn,vkShaders);framebufferEnd(&fb);dirty=false;}
  svcSleepThread(16'000'000);
 }
 framebufferClose(&fb);
 // Release input latch before the game to prevent A from selecting a title
 // option and to ensure native GS owns a clean default NWindow.
 if(act!=Action::Exit){for(unsigned i=0;i<30&&appletMainLoop();++i){padUpdate(&pad);if(!(padGetButtons(&pad)&(HidNpadButton_A|HidNpadButton_X|HidNpadButton_Plus)))break;svcSleepThread(16'000'000);}}
 return act;
}
#endif
}
#ifdef __SWITCH__
extern "C" int __real_main(int,char**);
extern "C" int __wrap_main(int argc,char**argv){auto a=shinobi_launcher::menu(argc,argv);if(a==shinobi_launcher::Action::Exit)return 0;return __real_main(shinobi_launcher::explicitElf(argc,argv)?argc:1,argv);}
#endif
