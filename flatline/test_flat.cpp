// Offline harness. usage: test_flat in.f32 out.f32 [sr] [key=value ...]
#include "Source/Leveler.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
int main(int argc, char** argv)
{
    if (argc < 3) return 1;
    double sr = 48000; fl::Params p; bool analyze = false;
    for (int i = 3; i < argc; ++i)
    {
        std::string a = argv[i]; auto eq = a.find('=');
        if (eq == std::string::npos) { sr = atof(argv[i]); continue; }
        std::string k = a.substr(0, eq); double v = atof(a.substr(eq + 1).c_str());
        if (k=="ceiling") p.ceilingDb=v; else if (k=="range") p.rangeDb=v; else if (k=="slope") p.slope=v;
        else if (k=="cutoff") p.cutoffHz=v; else if (k=="up") p.upAmt=v; else if (k=="down") p.downAmt=v;
        else if (k=="ratio") p.ratio=v; else if (k=="maxboost") p.maxBoostDb=v; else if (k=="maxcut") p.maxCutDb=v;
        else if (k=="dead") p.deadbandDb=v; else if (k=="speed") p.speed=v; else if (k=="gate") p.gateDb=v;
        else if (k=="follow") p.follow=v>0.5; else if (k=="trackmax") p.trackMaxHz=v; else if (k=="comp") p.compAmt=v;
        else if (k=="trim") p.trimDb=v; else if (k=="force") p.debugForceGainDb=v; else if (k=="analyze") analyze=v>0.5;
    }
    FILE* f = fopen(argv[1], "rb"); std::vector<float> in; float v;
    while (fread(&v, 4, 1, f) == 1) in.push_back(v);
    fclose(f);
    fl::Leveler lv; lv.prepare(sr); lv.setParams(p);
    if (analyze) lv.startAnalyze();
    std::vector<float> out = in; const int B = 512;
    for (size_t i = 0; i < in.size(); i += B)
    {
        int n = (int) std::min<size_t>(B, in.size() - i); float* ptr = out.data() + i;
        lv.setParams(p);
        lv.process(&ptr, 1, n);
    }
    f = fopen(argv[2], "wb"); fwrite(out.data(), 4, out.size(), f); fclose(f);
    printf("analyzeState=%d result=%.2f\n", lv.analyzeState(), lv.analyzeResult());
    return 0;
}
