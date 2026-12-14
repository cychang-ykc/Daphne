using System;
using System.Threading;
using System.Threading.Tasks;
using Xunit;

namespace DaphneMiku.Tests;

public class LoadOrderTests
{
    [Fact]
    public void ALaterLoadReplacesAnEarlierOne()
    {
        var o = new LoadOrder();
        var (a, ea) = o.Begin();
        Assert.False(o.Replaced(a, ea));
        var (b, eb) = o.Begin();
        Assert.True(o.Replaced(a, ea));
        Assert.False(o.Stopped(ea));   // replaced by a load, not stopped
        Assert.False(o.Replaced(b, eb));
        Assert.True(o.IsLatest(b));
    }

    [Fact]
    public void AStopReplacesEveryLoadBeforeItButNotTheNextOne()
    {
        var o = new LoadOrder();
        var (a, ea) = o.Begin();
        o.Stop();
        Assert.True(o.Stopped(ea));
        Assert.True(o.Replaced(a, ea));
        Assert.True(o.IsLatest(a));    // still the latest load, but stopped
        var (b, eb) = o.Begin();
        Assert.False(o.Replaced(b, eb));
    }

    [Fact]
    public async Task ALoadWaitingForTheOneBeforeCancelsItUntilItLeaves()
    {
        var o = new LoadOrder();
        var (a, _) = o.Begin();
        await o.Enter(a, () => throw new Exception("nothing before the first load"), () => false);
        var (b, _) = o.Begin();
        int cancels = 0;
        var enterB = o.Enter(b, () => Interlocked.Increment(ref cancels), () => false);
        await Task.Delay(300);
        Assert.False(enterB.IsCompleted);   // the first one has not left
        Assert.True(Volatile.Read(ref cancels) >= 3, $"cancelled {cancels} times in 0.3 s (every 50 ms)");
        o.Leave();
        await enterB.WaitAsync(TimeSpan.FromSeconds(2));
        int after = Volatile.Read(ref cancels);
        await Task.Delay(150);
        Assert.Equal(after, Volatile.Read(ref cancels));   // entered: no more cancels
        o.Leave();
    }

    [Fact]
    public async Task OnlyTheLatestWaitingLoadCancels()
    {
        // b waits behind a; c comes: b no longer cancels (it would cancel nothing of its own), c does
        var o = new LoadOrder();
        var (a, _) = o.Begin();
        await o.Enter(a, () => { }, () => false);
        var (b, _) = o.Begin();
        int byB = 0, byC = 0;
        var enterB = o.Enter(b, () => Interlocked.Increment(ref byB), () => false);
        await Task.Delay(120);
        var (c, _) = o.Begin();
        int bAtC = Volatile.Read(ref byB);
        var enterC = o.Enter(c, () => Interlocked.Increment(ref byC), () => false);
        await Task.Delay(300);
        Assert.Equal(bAtC, Volatile.Read(ref byB));
        Assert.True(Volatile.Read(ref byC) >= 3);
        o.Leave();   // a leaves: b enters (it then sees it was replaced and leaves at once, as DaphneEngine does)
        await enterB.WaitAsync(TimeSpan.FromSeconds(2));
        Assert.True(o.Replaced(b, 0));
        o.Leave();
        await enterC.WaitAsync(TimeSpan.FromSeconds(2));
        o.Leave();
    }

    [Fact]
    public async Task ADisposedEngineStopsCancelling()
    {
        var o = new LoadOrder();
        var (a, _) = o.Begin();
        await o.Enter(a, () => { }, () => false);
        var (b, _) = o.Begin();
        bool disposed = false;
        int cancels = 0;
        var enterB = o.Enter(b, () => Interlocked.Increment(ref cancels), () => Volatile.Read(ref disposed));
        await Task.Delay(120);
        Volatile.Write(ref disposed, true);
        await Task.Delay(100);
        int atDispose = Volatile.Read(ref cancels);
        await Task.Delay(200);
        Assert.Equal(atDispose, Volatile.Read(ref cancels));
        o.Leave();
        await enterB.WaitAsync(TimeSpan.FromSeconds(2));   // still enters once the gate is free
        o.Leave();
    }
}
