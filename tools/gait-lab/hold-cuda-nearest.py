"""Exact squared-distance nearest-neighbor search for projector training."""
import numpy as np
import torch

class ExactCudaNearest:
    def __init__(self, data):
        # Full float32 multiplication avoids TF32 rounding changing close ranks.
        torch.set_float32_matmul_precision('highest')
        self.data=torch.as_tensor(np.asarray(data,dtype=np.float32),device='cuda')
        self.norm=(self.data*self.data).sum(dim=1)

    @torch.no_grad()
    def query(self, queries, k=1, return_distance=False):
        if k!=1 or return_distance:
            raise ValueError('Training uses only nearest indices')
        indices=[]
        for start in range(0,len(queries),128):
            q=torch.as_tensor(np.asarray(queries[start:start+128],dtype=np.float32),device='cuda')
            distance=(q*q).sum(dim=1,keepdim=True)+self.norm[None]-2*(q@self.data.T)
            indices.append(distance.argmin(dim=1).cpu().numpy())
        return np.concatenate(indices)[:,None]
