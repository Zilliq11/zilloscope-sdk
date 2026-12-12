/* Cryptography of the firmware's HAL in the simulator, from Node's crypto module:
   sim/port/crypto.cpp calls these hooks, handed to the module as `zsCrypto`.
   A device does the same with mbedTLS. */
import {
  createCipheriv, createDecipheriv, createHash, createPrivateKey, createPublicKey, diffieHellman, randomFillSync,
  type DecipherChaCha20Poly1305, type Hash,
} from 'node:crypto';

/* DER prefixes of raw X25519 keys: PKCS #8 for a secret, SubjectPublicKeyInfo for a public key */
const X25519_SECRET_PREFIX = Buffer.from('302e020100300506032b656e04220420', 'hex');
const X25519_PUBLIC_PREFIX = Buffer.from('302a300506032b656e032100', 'hex');
const TAG_BYTES = 16;

export interface FirmwareCrypto {
  random(out: Uint8Array): void;
  x25519(secret: Uint8Array, peer: Uint8Array | null): Uint8Array | null;
  sha256Begin(): void;
  sha256Update(data: Uint8Array): void;
  sha256Finish(): Uint8Array;
  aeadSeal(key: Uint8Array, nonce: Uint8Array, ad: Uint8Array, data: Uint8Array): Uint8Array;
  aeadOpenBegin(slot: number, key: Uint8Array, nonce: Uint8Array, ad: Uint8Array): void;
  aeadOpenUpdate(slot: number, data: Uint8Array): Uint8Array;
  aeadOpenFinish(slot: number, tag: Uint8Array): boolean;
}

export function x25519Secret(secret: Uint8Array) {
  return createPrivateKey({ key: Buffer.concat([X25519_SECRET_PREFIX, secret]), format: 'der', type: 'pkcs8' });
}

export function x25519Public(publicKey: Uint8Array) {
  return createPublicKey({ key: Buffer.concat([X25519_PUBLIC_PREFIX, publicKey]), format: 'der', type: 'spki' });
}

/** X25519: the public key of `secret`, or the secret shared with `peer`. Null on failure. */
export function x25519(secret: Uint8Array, peer: Uint8Array | null): Uint8Array | null {
  try {
    const privateKey = x25519Secret(secret);
    if (!peer) {
      const der = createPublicKey(privateKey).export({ format: 'der', type: 'spki' });
      return new Uint8Array(der.subarray(X25519_PUBLIC_PREFIX.length));
    }
    return new Uint8Array(diffieHellman({ privateKey, publicKey: x25519Public(peer) }));
  } catch {
    return null;
  }
}

export function aeadSeal(key: Uint8Array, nonce: Uint8Array, ad: Uint8Array, data: Uint8Array): Uint8Array {
  const cipher = createCipheriv('chacha20-poly1305', key, nonce, { authTagLength: TAG_BYTES });
  cipher.setAAD(ad, { plaintextLength: data.length });
  return new Uint8Array(Buffer.concat([cipher.update(data), cipher.final(), cipher.getAuthTag()]));
}

export function firmwareCrypto(): FirmwareCrypto {
  let hash: Hash | undefined;
  const opens = new Map<number, DecipherChaCha20Poly1305>();

  return {
    random: (out) => { randomFillSync(out); },
    x25519,
    sha256Begin: () => { hash = createHash('sha256'); },
    sha256Update: (data) => { hash?.update(data); },
    sha256Finish: () => {
      const digest = new Uint8Array(hash?.digest() ?? new Uint8Array(32));
      hash = undefined;
      return digest;
    },
    aeadSeal,
    aeadOpenBegin: (slot, key, nonce, ad) => {
      const decipher = createDecipheriv('chacha20-poly1305', key, nonce, { authTagLength: TAG_BYTES });
      // The length is only read for CCM, and unknown here: the message comes in pieces.
      decipher.setAAD(ad, { plaintextLength: 0 });
      opens.set(slot, decipher);
    },
    aeadOpenUpdate: (slot, data) => {
      const decipher = opens.get(slot);
      return decipher ? new Uint8Array(decipher.update(data)) : new Uint8Array(data.length);
    },
    aeadOpenFinish: (slot, tag) => {
      const decipher = opens.get(slot);
      opens.delete(slot);
      if (!decipher) return false;
      decipher.setAuthTag(tag);
      try {
        decipher.final();
        return true;
      } catch {
        return false;
      }
    },
  };
}
