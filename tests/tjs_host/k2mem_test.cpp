// Uji K2Mem.h di host: g++ -std=c++14 k2mem_test.cpp -ldl
#include "../../src/core/environ/K2Mem.h"
#include <vector>
int main() {
	long a[k2mem::NGRUP], b[k2mem::NGRUP];
	k2mem::baca(a);
	char *p = (char *)malloc(64 << 20); memset(p, 1, 64 << 20);
	k2mem::baca(b);
	printf("naik %ld MB (malloc+anon)\n", (b[k2mem::MALLOC] + b[k2mem::ANON] - a[k2mem::MALLOC] - a[k2mem::ANON]) / 1024);
	bool ok = k2mem::grup("[anon:scudo:secondary]") == k2mem::MALLOC && k2mem::grup("[anon:dalvik-main space]") == k2mem::JAVA &&
		k2mem::grup("/dev/mali0") == k2mem::GPU && k2mem::grup("/data/app/x/lib/libgame.so") == k2mem::KODE && k2mem::grup("") == k2mem::ANON;
	puts(ok ? "grup OK" : "grup SALAH");
	puts(k2mem::rinci().c_str());
	free(p);
}
