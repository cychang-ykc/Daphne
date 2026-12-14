using System;
using System.Threading;
using System.Threading.Tasks;

namespace DaphneMiku;

/// <summary>
/// The order of loads and stops in DaphneEngine (N4 "Windows 擴充"), apart from MIKU so it can be unit-tested
/// (tests/Daphne.Extension.Tests, #100).
///
/// Every load takes a number (Begin) and the stop count at that moment (its epoch). A later load replaces it; a stop
/// (Stop) replaces every load begun before it. Loads run one at a time (Enter / Leave): one that waits for the one
/// before keeps cancelling that one (cancelEarlier: dc_cancel) every 50 ms while it is the latest, because the earlier
/// one may not have reached dc_load yet, where a cancel takes effect.
/// </summary>
sealed class LoadOrder
{
    long _epoch, _seq;
    readonly SemaphoreSlim _gate = new(1, 1);

    /// <summary>A new load: its number and the stop count it started under.</summary>
    public (long Mine, long Epoch) Begin()
    {
        long mine = Interlocked.Increment(ref _seq);
        return (mine, Interlocked.Read(ref _epoch));   // a stop from here on: this load does not play
    }

    /// <summary>A stop: every load begun before it is replaced.</summary>
    public void Stop() => Interlocked.Increment(ref _epoch);

    public bool IsLatest(long mine) => mine == Interlocked.Read(ref _seq);
    public bool Stopped(long epoch) => epoch != Interlocked.Read(ref _epoch);
    /// <summary>A later load or a stop came since this load began.</summary>
    public bool Replaced(long mine, long epoch) => !IsLatest(mine) || Stopped(epoch);

    /// <summary>
    /// Waits for the load before to leave, cancelling it every 50 ms while this one is the latest (cancelEarlier
    /// returns at once and only touches a load in progress, which can only be the earlier one while this one waits).
    /// Stops cancelling once disposed() is true.
    /// </summary>
    public async Task Enter(long mine, Action cancelEarlier, Func<bool> disposed)
    {
        var enter = _gate.WaitAsync();
        while (!enter.IsCompleted && !disposed())
        {
            if (IsLatest(mine)) cancelEarlier();
            await Task.WhenAny(enter, Task.Delay(50));
        }
        await enter;
    }

    public void Leave() => _gate.Release();
}
