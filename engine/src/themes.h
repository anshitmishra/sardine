#pragma once
// New contexts by theme, built from the FACT terms
static Term FC(int a) {
  return T(FACT, a);
}

static Term BT(int a, int q = 0) {
  return T(BYTE, a, 0, 0, q);
}

static Term OR(int a) {
  return T(ORD, a);
}

static Term TK(int a) {
  return T(TOKEN, a);
}

static Term CL(int a) {
  return T(CLASS, a);
}

static vector<pair<string, vector<Ctx>>> themes() {
  return {{"line",
           {C({FC(0)}), C({FC(10)}), C({FC(11)}), C({FC(10), OR(1)}), C({FC(11), TK(0)}), C({FC(10), FC(24)}),
            C({FC(24)}), C({FC(11), OR(2)})}},
          {"gaps",
           {C({TK(0), FC(2)}), C({TK(0), FC(2), TK(1)}), C({FC(3)}), C({FC(3), TK(0)}), C({FC(4)}), C({FC(5)}),
            C({FC(6)}), C({TK(5), FC(7)})}},
          {"names",
           {C({FC(8)}), C({FC(9)}), C({FC(1), TK(0)}), C({FC(1), OR(2)}), C({FC(1), FC(2), TK(0)}), C({TK(0), TK(4)}),
            C({FC(26), FC(1)}), C({TK(0), FC(7)})}},
          {"brackets",
           {C({FC(13)}), C({FC(12), FC(13)}), C({FC(12), TK(0)}), C({FC(12), OR(2)}), C({FC(14), OR(1)}),
            C({FC(25), FC(12), TK(0)}), C({FC(14), TK(0)}), C({FC(12), FC(14)})}},
          {"followed",
           {C({FC(15)}), C({FC(15), OR(1)}), C({FC(16), OR(2)}), C({FC(16), TK(0)}), C({FC(17), FC(15)}),
            C({FC(16), FC(2)}), C({FC(15), TK(1)}), C({FC(16), FC(10)})}},
          {"zeros",
           {C({FC(18)}), C({FC(18), OR(1)}), C({FC(20), OR(1)}), C({FC(21), OR(1)}), C({FC(20), FC(21), FC(22)}),
            C({FC(27), T(COL, 4)}), C({FC(23), OR(1)}), C({FC(19), BT(4)})}},
          {"sparse1",
           {C({BT(1), BT(3)}), C({BT(1), BT(4)}), C({BT(2)}), C({BT(3)}), C({BT(2), BT(3)}), C({BT(3), BT(4)}),
            C({BT(1), BT(6)}), C({BT(3), BT(6)})}},
          {"sparse2",
           {C({BT(1), BT(3), BT(5)}), C({BT(2), BT(4), BT(6)}), C({BT(4)}), C({BT(5)}), C({BT(4), BT(5)}),
            C({BT(5), BT(6)}), C({BT(2), BT(4)}), C({BT(1), BT(5)})}},
          {"shapes",
           {C({CL(8)}), C({CL(8), OR(1)}), C({CL(6), TK(0)}), C({CL(5), OR(2)}),
            C({BT(1, 5), BT(2, 5), BT(3, 5), BT(4, 5)}), C({BT(1, 4), BT(2, 4), BT(3, 4)}),
            C({BT(1, 2), BT(2, 5), BT(3, 5), BT(4, 5)}), C({BT(1, 3), BT(2, 3), BT(3, 3)})}},
          {"code1",
           {C({T(X86, 6, 2)}), C({T(X86, 7, 2)}), C({T(X86, 8, 2)}), C({T(X86, 9, 2)}), C({T(X86, 10, 2)}),
            C({T(X86, 11, 2)}), C({T(X86, 12, 2)}), C({T(X86, 13, 2)})}},
          {"code2",
           {C({T(X86, 14, 2)}), C({T(X86, 15, 2)}), C({T(X86, 16, 2)}), C({T(X86, 17, 2)}), C({T(X86, 18, 2)}),
            C({T(X86, 19, 2)}), C({T(X86, 20, 2)}), C({T(X86, 21, 2)})}},
          {"here",
           {C({FC(29), TK(0)}), C({FC(28)}), C({FC(28), OR(1)}), C({FC(32)}), C({FC(32), OR(1)}), C({FC(33), OR(1)}),
            C({FC(33), TK(0)}), C({FC(30), OR(1)})}},
          {"keyed",
           {C({FC(36)}), C({FC(35), TK(0)}), C({FC(35), OR(1)}), C({FC(37)}), C({FC(34)}), C({FC(34), OR(1)}),
            C({FC(34), TK(0)}), C({FC(38), FC(10)})}}};
}
