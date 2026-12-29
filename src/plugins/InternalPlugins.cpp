#include "ncbind/ncbind.hpp"
//extern void InitPlugin_CSVParser();

void TVPLoadInternalPlugins()
{
    ncbAutoRegister::AllRegist();
	ncbAutoRegister::LoadModule(TJS_W("xp3filter.dll"));
	// [k2-S28] skrip game memakai Layer.shrinkCopyFast tanpa Plugins.link; tanpa ini mini player melempar error tiap tick
	ncbAutoRegister::LoadModule(TJS_W("shrinkCopy.dll"));
	// [k2-S68] Magalumina memakai Layer.clipAlphaRect tanpa Plugins.link
	ncbAutoRegister::LoadModule(TJS_W("layerExBTOA.dll"));
    //InitPlugin_CSVParser();
}

void TVPUnloadInternalPlugins()
{
    ncbAutoRegister::AllUnregist();
}

bool TVPLoadInternalPlugin(const ttstr &_name)
{
	return ncbAutoRegister::LoadModule(TVPExtractStorageName(_name));
}