"""Explicit xorshift32, separate deterministic streams; no Python random-version dependency."""
import hashlib
class RNG:
    def __init__(self,seed,label='layout'):
        self.state=int.from_bytes(hashlib.sha256((str(seed)+':'+label).encode('ascii')).digest()[:4],'little') or 1
    def next(self,n):
        x=self.state;x^=(x<<13)&0xffffffff;x^=x>>17;x^=(x<<5)&0xffffffff
        self.state=x&0xffffffff
        return self.state%n if n>0 else 0
    def choose(self,a):return a[self.next(len(a))]
    def shuffle(self,a):
        for i in range(len(a)-1,0,-1):
            j=self.next(i+1);a[i],a[j]=a[j],a[i]
    def between(self,a,b):return a+self.next(b-a+1)
