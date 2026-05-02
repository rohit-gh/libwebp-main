sed -n '478,526p' src/dsp/enc_sse2.c | sed 's/SSE2/AVX2/g' > src/dsp/enc_avx2.c.ft
sed -n '335,431p' src/dsp/enc_sse2.c | sed 's/SSE2/AVX2/g' > src/dsp/enc_avx2.c.ft1
cat src/dsp/enc_avx2.c.ft1 src/dsp/enc_avx2.c.ft > src/dsp/enc_avx2.c.ft2
sed -n '1401,1531p' src/dsp/enc_sse2.c | sed 's/SSE2/AVX2/g' > src/dsp/enc_avx2.c.qb
