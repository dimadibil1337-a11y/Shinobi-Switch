#include "runtime/ps2_vu1_compiled.h"
#include "gpu35_cache.h"
#include <cstring>
namespace vu1prog_f6c432a61666cd71_gpu35 {void run(ps2x::vu1c::Exec&,uint32_t);}
using namespace ps2x::vu1c;
namespace {Program wrapped{};ProgramFn cpu=nullptr;void dispatch(Exec&x,uint32_t pc){if(vu35::active())vu1prog_f6c432a61666cd71_gpu35::run(x,pc);else cpu(x,pc);}}
extern "C" void __real_register(const Program*) asm("__real__ZN4ps2x4vu1c15registerProgramEPKNS0_7ProgramE");
extern "C" void __wrap_register(const Program*) asm("__wrap__ZN4ps2x4vu1c15registerProgramEPKNS0_7ProgramE");
extern "C" void __wrap_register(const Program*p){if(p&&p->name&&strcmp(p->name,"vu1prog_f6c432a61666cd71")==0){cpu=p->run;wrapped=*p;wrapped.run=dispatch;__real_register(&wrapped);}else __real_register(p);}
