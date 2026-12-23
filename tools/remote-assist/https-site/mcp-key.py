# Synthetic CI only; public ephemeral key is safe in artifact name, secret remains runner-local.
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey,X25519PublicKey
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.primitives import hashes
import os,sys
root=X25519PublicKey.from_public_bytes(bytes.fromhex(sys.argv[1]));k=X25519PrivateKey.generate()
s=HKDF(algorithm=hashes.SHA256(),length=16,salt=b"mikeos-mcp-dummy",info=b"synthetic-test-only").derive(k.exchange(root))
fd=os.open(sys.argv[2],os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600)
with os.fdopen(fd,"wb") as f:f.write(s)
print(k.public_key().public_bytes_raw().hex())
