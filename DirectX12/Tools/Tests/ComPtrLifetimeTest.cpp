#include <Windows.h>
#include "99_Utility/ComPtr/ComPtr.h"

class TestUnknown final : public IUnknown
{
public:
    ULONG Count = 1;
    bool UsedAfterRelease = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** Out) override
    {
        if (Count == 0) { UsedAfterRelease = true; return E_FAIL; }
        *Out = static_cast<IUnknown*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++Count; }
    ULONG STDMETHODCALLTYPE Release() override { return --Count; }
};

int main()
{
    TestUnknown object{};
    MyComPtr<IUnknown> ptr{};
    ptr.Attach(&object);
    const HRESULT result = ptr.As(ptr);
    if (object.UsedAfterRelease || FAILED(result) || object.Count != 1 || ptr.Get() != &object) { return 1; }
    ptr.Reset();
    return object.Count == 0 ? 0 : 2;
}