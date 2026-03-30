#include <iostream>
#include <functional>
#include <mutex>
#include <string>
#include <stdexcept>

// =======================
// HSCAA.1.2 — Return value unused
// =======================

int compute() {
    return 42;
}

void test_return_unused() {
    compute();          // ❌ violation
    (void)compute();    // ✅ OK
}

// =======================
// HSCAA.2.1 — Unused variable
// =======================

void test_unused_variable() {
    int x = 10;         // ❌ violation

    std::mutex m;
    std::lock_guard<std::mutex> guard(m);  // ✅ RAII (should NOT warn)
}

// =======================
// HSCAA.2.2 — Unused parameter
// =======================

void func_unused_param(int a, int b) {
    (void)b;
    // ❌ 'a' unused
}

// =======================
// HSCAA.2.3 — Unused type
// =======================

void test_unused_type() {
    struct Temp { int x; };   // ❌ violation (never used)
}

// =======================
// HSCAA.2.4 — Unused function
// =======================

static void unused_static_function() {  // ❌ violation
}

// =======================
// HSCAS.1.1 — Throw pointer
// =======================

void test_throw_pointer() {
    int x = 10;
    throw &x;    // ❌ violation
}

// =======================
// HSCAS.4.1 — noexcept rules
// =======================

class BadMove {
public:
    BadMove() {}

    BadMove(BadMove&&) {}                 // ❌ move ctor not noexcept
    BadMove& operator=(BadMove&&) {       // ❌ move assign not noexcept
        return *this;
    }

    ~BadMove() noexcept(false) {}         // ❌ destructor throws

    friend void swap(BadMove&, BadMove&); // ❌ swap not noexcept
};

// =======================
// HSCAG.4.2 — Function hiding
// =======================

class Base {
public:
    void foo(int) {}
};

class Derived : public Base {
public:
    void foo(double) {}   // ❌ hides Base::foo(int)
};

// =======================
// HSCAG.4.3 — Dependent base lookup
// =======================

typedef int DataType;
void helper();

template<typename T>
struct Core {
    typedef T DataType;
    void helper() {}
};

template<typename T>
struct Module : Core<T> {
    void run() {
        DataType val = 0;   // ❌ resolves global
        helper();           // ❌ resolves global
    }
};

// =======================
// HSCAG.8.3 — Dangling pointer
// =======================

void test_dangling() {
    int* ptr;
    {
        int x = 5;
        ptr = &x;   // ❌ violation
    }
}

// =======================
// HSCAG.8.4 — Missing ref-qualifier
// =======================

struct BadRef {
    BadRef& self() { return *this; }   // ❌ should be &
};

// =======================
// HSCAP.1.2 — Base not initialized
// =======================

class Root {
public:
    Root(int) {}
};

class Child : public Root {
public:
    Child() : Root(10) {}
};

class Leaf : public Child {
public:
    Leaf() {}   // ❌ Root not explicitly initialized
};

// =======================
// HSCAN.1.2 — Mixed inheritance
// =======================

class R {};
class A : public virtual R {};
class B : public R {};

class C : public A, public B {};  // ❌ violation

// =======================
// HSCAN.3.1 — virtual/override misuse
// =======================

class Parent {
public:
    virtual void f() {}
};

class ChildBad : public Parent {
public:
    virtual void f() override {}  // ❌ redundant
};

// =======================
// HSCAN.3.2 — Default args mismatch
// =======================

class P {
public:
    virtual void g(int x = 0) {}
};

class C2 : public P {
public:
    void g(int x = 5) override {}   // ❌ mismatch
};

// =======================
// HSCAN.3.4 — Member pointer compare
// =======================

class X {
public:
    virtual void f() {}
};

void test_member_ptr() {
    if (&X::f == nullptr) {}        // ✅ allowed
    if (&X::f == &X::f) {}          // ❌ violation
}

// =======================
// HSCAP.1.1 — Virtual in ctor
// =======================

class BadCtor {
public:
    BadCtor() {
        init();   // ❌ virtual call in ctor
    }

    virtual void init() {}
};

// =======================
// HSCAP.1.3 — implicit conversion
// =======================

class Implicit {
public:
    Implicit(int x) {}   // ❌ should be explicit
};

// =======================
// HSCAP.1.4 — uninitialized member
// =======================

class BadInit {
    int x;
public:
    BadInit() {}   // ❌ x uninitialized
};

// =======================
// HSCAR.8.1 — template specialization
// =======================

template<typename T>
void process(T) {}

template<>
void process<int>(int) {}   // ❌ violation

// =======================
// HSCAI.2.2 — C-style cast
// =======================

void test_cast() {
    int x = 10;
    float y = (float)x;   // ❌ violation
}

// =======================
// HSCAI.2.5 — reinterpret_cast
// =======================

void test_reinterpret() {
    int x = 10;
    float* p = reinterpret_cast<float*>(&x); // ❌ violation
}

// =======================
// HSCAJ.4.1 — missing else
// =======================

void test_if(int x) {
    if (x > 0) {}
    else if (x < 0) {}
    // ❌ missing else
}

// =======================
// MAIN
// =======================

int main() {
    test_return_unused();
    test_unused_variable();
    func_unused_param(1, 2);
    test_unused_type();

    try {
        test_throw_pointer();
    } catch (...) {}

    BadMove b1, b2;
    swap(b1, b2);

    Derived d;
    d.foo(10);

    Module<int> m;
    m.run();

    test_dangling();

    BadRef br;
    br.self();

    C obj;

    ChildBad cb;
    cb.f();

    C2 c2;
    c2.g();

    test_member_ptr();

    BadCtor bc;

    Implicit imp = 10;

    BadInit bi;

    process(10);

    test_cast();
    test_reinterpret();

    test_if(5);

    return 0;
}
