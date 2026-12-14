#include <cuda_runtime.h>
#include "preview.h"
#include "preview_weights.h"

/* 主机端串行提交，每个线程块评估一个局面。分块复用中间结果。 */
static __device__ PreviewPosition batch[PREVIEW_CAPACITY];
static __device__ int prior[PREVIEW_CAPACITY][GOBANG_CELLS];
enum { CHUNK = 512, STRIDE = GOBANG_SIZE + 2 };
static __device__ float features[CHUNK][GOBANG_CELLS][32];

static __device__ float sum_warp(float v)
{
    for (int k = 16; k; k /= 2)
        v += __shfl_down_sync(0xffffffff, v, k);
    return v;
}

static __global__ void evaluate_batch(int offset)
{
    int position = offset + blockIdx.x;
    const PreviewPosition &p = batch[position];
    int tid = threadIdx.x, lane = tid % 32, warp = tid / 32;
    int side = p.side;
    __shared__ float grid[STRIDE * STRIDE][32], partial[8][128], pooled[132], hidden[48], weight[64];

    /* 棋盘外补一圈零，四个方向查表得到每格的 32 个通道。 */
    for (int k = warp; k < STRIDE * STRIDE; k += 8)
    {
        int r = k / STRIDE - 1, c = k % STRIDE - 1;
        float h = 0;
        if ((unsigned)r < GOBANG_SIZE && (unsigned)c < GOBANG_SIZE)
        {
            const uint16_t *ids = p.cells[r * GOBANG_SIZE + c];
            if (ids[0] != UINT16_MAX)
            {
                for (int d = 0; d < 4; d++)
                    h += spatial_emb[ids[d]][lane];
                h += spatial_bias[side][lane];
            }
        }
        grid[k][lane] = fmaxf(0, h);
    }
    __syncthreads();

    /* 每个线程束处理一格，横纵相邻和对角相邻分别累加。 */
    float base = 0, peak = 0, extra = 0, high = 0;
    for (int i = warp; i < GOBANG_CELLS; i += 8)
    {
        if (p.cells[i][0] >= PREVIEW_PATTERNS)
            continue;
        int k = (i / GOBANG_SIZE + 1) * STRIDE + 1 + i % GOBANG_SIZE;
        float h = grid[k][lane];
        float a = grid[k-1][lane] + grid[k+1][lane] + grid[k-STRIDE][lane] + grid[k+STRIDE][lane];
        float d = grid[k-STRIDE+1][lane] + grid[k+STRIDE-1][lane]
                + grid[k-STRIDE-1][lane] + grid[k+STRIDE+1][lane];
        float t = spatial_post[side][lane];
        #pragma unroll
        for (int j = 0; j < 32; j++)
            t += spatial_kernel[j][lane] * __shfl_sync(0xffffffff, h, j);
        #pragma unroll
        for (int j = 0; j < 32; j++)
            t += spatial_kernel[32+j][lane] * __shfl_sync(0xffffffff, a, j);
        #pragma unroll
        for (int j = 0; j < 32; j++)
            t += spatial_kernel[64+j][lane] * __shfl_sync(0xffffffff, d, j);
        float u = fmaxf(0, t);
        features[blockIdx.x][i][lane] = u;
        base += h;
        peak = fmaxf(peak, h);
        extra += u;
        high = fmaxf(high, u);
    }
    partial[warp][lane] = base;
    partial[warp][lane+32] = extra;
    partial[warp][lane+64] = peak;
    partial[warp][lane+96] = high;
    __syncthreads();

    /* 两组通道分别计算全盘的总和与最大值，再加入行棋方、手数和局面分。 */
    if (tid < 128)
    {
        float v = 0;
        for (int j = 0; j < 8; j++)
            v = tid < 64 ? v + partial[j][tid] : fmaxf(v, partial[j][tid]);
        pooled[tid] = tid < 64 ? v / 16 : v;
    }
    if (tid == 0)
    {
        pooled[128] = 1 - side;
        pooled[129] = side;
        pooled[130] = p.stones / 60.f;
        pooled[131] = p.potential / 1600.f;
    }
    __syncthreads();
    if (tid < 48)
    {
        float v = spatial_b1[tid];
        for (int j = 0; j < 132; j++)
            v += spatial_l1[j*48 + tid] * pooled[j];
        hidden[tid] = fmaxf(0, v);
    }
    __syncthreads();
    /* 用全局特征生成这一局面的排序权重，最后给每个有效空点打分。 */
    if (tid < 64)
    {
        float v = spatial_pb[side][tid];
        for (int j = 0; j < 48; j++)
            v += spatial_po[j*64 + tid] * hidden[j];
        weight[tid] = v;
    }
    __syncthreads();
    for (int i = warp; i < GOBANG_CELLS; i += 8)
    {
        if (p.cells[i][0] >= PREVIEW_PATTERNS)
        {
            if (lane == 0)
                prior[position][i] = -24576;
            continue;
        }
        int k = (i / GOBANG_SIZE + 1) * STRIDE + 1 + i % GOBANG_SIZE;
        float v = sum_warp(grid[k][lane] * weight[lane] + features[blockIdx.x][i][lane] * weight[lane+32]);
        if (lane == 0)
            prior[position][i] = (int)(v * 2048);
    }
}

extern "C" int preview_start(void)
{
    cudaFuncAttributes attr;
    return cudaFuncGetAttributes(&attr, evaluate_batch) == cudaSuccess;
}

extern "C" int preview_infer(const PreviewPosition *positions, int count, int policy[][GOBANG_CELLS])
{
    if (count < 1 || count > PREVIEW_CAPACITY ||
        cudaMemcpyToSymbol(batch, positions, count * sizeof(*positions)) != cudaSuccess)
        return 0;
    for (int start = 0; start < count; start += CHUNK)
    {
        int size = count - start < CHUNK ? count - start : CHUNK;
        evaluate_batch<<<size, 256>>>(start);
        if (cudaGetLastError() != cudaSuccess)
            return 0;
    }
    return cudaMemcpyFromSymbol(policy, prior, count * sizeof(prior[0])) == cudaSuccess;
}
