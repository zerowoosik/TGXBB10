#include <stdarg.h>
#include <stdlib.h>
#include <typeinfo>

extern "C" void _ZdlPv(void *p);
extern "C" void _ZdaPv(void *p);

extern "C" void _ZdlPvj(void *p, unsigned int)
{
    _ZdlPv(p);
}

extern "C" void _ZdaPvj(void *p, unsigned int)
{
    _ZdaPv(p);
}

namespace std {
void __throw_out_of_range(char const *);

struct _Sp_make_shared_tag {
    static bool _S_eq(type_info const &);
};

void __throw_out_of_range_fmt(char const *fmt, ...)
{
    __throw_out_of_range(fmt ? fmt : "out_of_range");
}

bool _Sp_make_shared_tag::_S_eq(type_info const &)
{
    return false;
}
}
