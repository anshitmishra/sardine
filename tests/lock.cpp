// Checks src/lock.h against the examples printed in RFC 7914 and RFC 8439, and prints values for comparison with
// another implementation.
#include "../engine/src/lock.h"
static string hex(const U8* p, size_t n) {
  string s;
  char b[3];
  for (size_t i = 0; i < n; i++) {
    sprintf(b, "%02x", p[i]);
    s += b;
  }
  return s;
}
static vector<U8> un(string h) {
  vector<U8> v;
  for (size_t i = 0; i + 1 < h.size(); i += 2) v.push_back((U8)stoi(h.substr(i, 2), nullptr, 16));
  return v;
}
int bad = 0;
static void eq(const char* n, string a, string b) {
  printf("  %-28s %s\n", n, a == b ? "ok" : "FAIL");
  if (a != b) {
    bad++;
    printf("    %s\n    %s\n", a.c_str(), b.c_str());
  }
}
int main(int ac, char** av) {
  using namespace lockx;
  U8 o[64];
  if (ac > 1) {
    U8 k[32];
    scrypt(av[1], (const U8*)av[2], strlen(av[2]), atoi(av[3]), 8, atoi(av[4]), k, 32);
    printf("%s\n", hex(k, 32).c_str());
    return 0;
  }
  scrypt("", (const U8*)"", 0, 4, 1, 1, o, 64);
  eq("scrypt, RFC 7914 example 1", hex(o, 64),
     "77d6576238657b203b19ca42c18a0497f16b4844e3074ae8dfdffa3fede21442fcd0069ded0948f8326a753a0fc81f17e8d3e0fb2e0d3628c"
     "f35e20c38d18906");
  scrypt("password", (const U8*)"NaCl", 4, 10, 8, 16, o, 64);
  eq("scrypt, RFC 7914 example 2", hex(o, 64),
     "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8"
     "360cbdfa2cc0640");
  auto key = un("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"),
       nonce = un("070000004041424344454647"), aad = un("50515253c0c1c2c3c4c5c6c7");
  string t =
      "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be "
      "it.";
  vector<U8> d(t.begin(), t.end());
  U8 tag[16];
  seal(key.data(), nonce.data(), aad.data(), aad.size(), d.data(), d.size(), tag);
  eq("encryption, RFC 8439 2.8.2", hex(d.data(), d.size()),
     "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fafb69da92728b1a71de0a9e060b290"
     "5d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d26586cec64b61"
     "16");
  eq("tag, RFC 8439 2.8.2", hex(tag, 16), "1ae10b594f09e26a7e902ecbd0600691");
  eq("opens again",
     unseal(key.data(), nonce.data(), aad.data(), aad.size(), d.data(), d.size(), tag) ? string(d.begin(), d.end())
                                                                                       : "refused",
     t);
  seal(key.data(), nonce.data(), aad.data(), aad.size(), d.data(), d.size(), tag);
  int caught = 0;
  for (size_t i = 0; i < d.size(); i++) {
    auto e = d;
    e[i] ^= 1;
    caught += !unseal(key.data(), nonce.data(), aad.data(), aad.size(), e.data(), e.size(), tag);
  }
  eq("every changed byte refused", to_string(caught), to_string(d.size()));
  // RFC 8439 A.3 cases that hit the final reduction of Poly1305
  auto poly = [&](string k, string m) {
    auto K = un(k), M = un(m);
    Poly p(K.data());
    p.padded(M.data(), M.size());
    U8 r[16];
    p.end(r);
    return hex(r, 16);
  };
  const string z(32, '0'), f(32, 'f');
  eq("Poly1305 A.3 #7", poly("02" + z.substr(2) + z, f), "03" + z.substr(2));
  eq("Poly1305 A.3 #8", poly("02" + z.substr(2) + f, "02" + z.substr(2)), "03" + z.substr(2));
  eq("Poly1305 A.3 #9", poly("01" + z.substr(2) + z, f + "f0" + f.substr(2) + "11" + z.substr(2)), "05" + z.substr(2));
  eq("Poly1305 A.3 #10",
     poly("01" + z.substr(2) + z,
          f + "fb" + "fe" + "fefefefefefefefefefefefefefe" + "01010101010101010101010101010101"),
     z);
  eq("Poly1305 A.3 #11", poly("02" + z.substr(2) + z, "fdffffffffffffffffffffffffffffff"),
     "faffffffffffffffffffffffffffffff");
  printf("problems %d\n", bad);
  return bad;
}
