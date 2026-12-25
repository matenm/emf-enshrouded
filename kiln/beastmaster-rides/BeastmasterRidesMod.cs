// Beastmaster Rides: the saddle for Beastmaster's beasts. Beastmaster (the Lua mod) decides who may ride which beast and
// asks here over Kiln's bridge; Kiln's ride seat holds the rider, steers the beast and sets them down safely.
//   beastmaster-rides:ride.begin v1  {entity, rider, height, forward, strike?}  -> {ok, error}
//   beastmaster-rides:ride.end v1    {entity}                          -> {ok, error}
//   beastmaster-rides:ride.changed v1 (notice, on the server)          {entity, rider, state, reason}
//     state: "riding" once the rider sits, "ended" when the ride is over (also when it never began).
//     strike: the attack sequence (a GUID) the beast plays when its rider presses Jump.
// The rider moves with the beast's chest, so they lean and bob with it. The rider holds Sneak for a second to get off.
using System.Collections.Concurrent;
using System.Numerics;
using System.Text.Json;
using Kiln;

namespace BeastmasterRides;

public sealed class BeastmasterRidesMod : Mod
{
    private const float BoardingRange = 6;
    private const double GetOffSeconds = 1;
    private const double StrikeRestSeconds = 2.5;
    private const string BackSlot = "Chest";   // every four-legged body of the game has it
    private const double StillSeconds = 1;     // the beast stood this long: its chest is where it is at rest
    private const double LookAgainSeconds = 0.25;  // two readings this far apart that agree are the chest at rest
    private const double GiveUpSeconds = 4;    // standing, but its chest never still: the seat stays as it is
    private const int BodyWaitTicks = 180;  // a beast just called needs a few steps before it can carry anyone

    // The game's own loop of a player sitting on a chair (Sit_Chair_Loop).
    private const string SitPose = "sit", SitClip = "8eda1470-8ed4-4070-bf05-93cc27fe7b73";

    private abstract record Request(uint Entity);
    private sealed record Begin(uint Entity, uint Rider, float Height, float Forward, Guid? Strike) : Request(Entity);
    private sealed record Stop(uint Entity) : Request(Entity);

    private sealed class Ride
    {
        internal required EntityId Rider;
        internal required EntityRef Body;
        internal required AttachmentOffset Saddle;
        internal RideSessionId Id;
        internal int Waited;
        internal bool Riding;
        internal PlayerInputSession? Input;
        internal AnimationLease? Sit;
        internal double Sneaked;
        internal Guid? Strike;
        internal double StrikeRest;
        internal bool JumpHeld;
        internal AttachmentOffset? Rest;   // where the chest was at rest, as the seat has it
        internal AttachmentOffset? Seen;
        internal double Still, NextLook;
        internal WorldPosition? At;
    }

    private readonly ConcurrentQueue<Request> _requests = new();
    private readonly Dictionary<uint, Ride> _rides = new();
    private EmfLuaHook? _changed;

    public override void OnBoot(BootContext boot)
    {
        var pose = PlayerAnimStates.DefinePose(boot, SitPose, SitClip, blendIn: 0.2f);
        if (pose.Status == PlayerAnimStateStatus.Refused) Log.Warn($"Riders do not sit down: {pose.Reason}");
    }

    public override void OnLoad()
    {
        _changed = Context.EmfLua.Hook("ride.changed", 1);
        Context.EmfLua.Provide("ride.begin", 1, (_, r) => Take(r, e => new Begin(e, Id(r, "rider"), Num(r, "height"), Num(r, "forward"),
            r.TryGetProperty("strike", out var s) && s.ValueKind == JsonValueKind.String && s.TryGetGuid(out var strike) ? strike : null)));
        Context.EmfLua.Provide("ride.end", 1, (_, r) => Take(r, e => new Stop(e)));
        Context.Tick.Pre += OnTick;
    }

    private JsonElement Take(JsonElement r, Func<uint, Request> make)
    {
        if (!Capabilities.Is("attachments.player"))
            return Answer(Capabilities.Why("attachments.player") ?? "riding is not available here");
        var request = Id(r, "entity") is var e and not 0 ? make(e) : null;
        if (request is null or Begin { Rider: 0 }) return Answer("entity and rider are needed");
        _requests.Enqueue(request);
        return Answer(null);
    }

    private static JsonElement Answer(string? error) => JsonSerializer.SerializeToElement(new { ok = error is null, error });

    private static uint Id(JsonElement r, string key) =>
        r.ValueKind == JsonValueKind.Object && r.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.Number
        && v.TryGetDouble(out var d) && d is >= 0 and <= uint.MaxValue ? (uint)d : 0;

    private static float Num(JsonElement r, string key) =>
        r.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.Number && v.TryGetSingle(out var f) && float.IsFinite(f)
            ? Math.Clamp(f, -4, 4) : 0;

    private void OnTick(in TickInfo tick)
    {
        if (!Lifecycle.IsServerRunning || !World.Available)
        {
            _requests.Clear();
            _rides.Clear();
            return;
        }
        while (_requests.TryDequeue(out var request))
        {
            if (request is Stop && _rides.TryGetValue(request.Entity, out var on)) GetOff(request.Entity, on);
            else if (request is Begin b && !_rides.ContainsKey(b.Entity))
                _rides[b.Entity] = new Ride
                {
                    Rider = new EntityId(b.Rider), Body = EntityRef.Of(new EntityId(b.Entity)),
                    Saddle = new AttachmentOffset(new Vector3(0, b.Height, b.Forward), Quaternion.Identity),
                    Strike = b.Strike,
                };
        }
        foreach (var (entity, ride) in _rides.ToArray()) Step(entity, ride, tick.ClockDeltaTime.TotalSeconds);
    }

    private void Step(uint entity, Ride ride, double seconds)
    {
        if (ride.Id == default)
        {
            Board(entity, ride);
            return;
        }
        var now = RideSeats.Inspect(ride.Id);
        if (now.Status is RideStatus.Ended or RideStatus.Refused)
        {
            End(entity, ride, now.Reason.ToString());
            return;
        }
        if (now.Status != RideStatus.Active) return;
        if (!ride.Riding)
        {
            ride.Riding = true;
            ride.Input = PlayerStates.InputSessionOf(ride.Rider);
            var sit = PlayerAnimStates.RequestPose(ride.Rider, SitPose, priority: 10);
            ride.Sit = sit.Lease;
            if (!sit.Ok) Log.Warn($"The rider does not sit down: {sit.Reason}");
            Tell(entity, ride, "riding", "");
        }
        if (ride.Input is not { } input) return;
        var held = PlayerStates.InputOf(input).Held;
        ride.Sneaked = (held & PlayerInputButtons.Sneak) != 0 ? ride.Sneaked + seconds : 0;
        if (ride.Sneaked >= GetOffSeconds) RideSeats.End(ride.Id);
        var jump = (held & PlayerInputButtons.Jump) != 0;
        ride.StrikeRest = Math.Max(0, ride.StrikeRest - seconds);
        if (jump && !ride.JumpHeld && ride.StrikeRest <= 0 && ride.Strike is { } strike
            && Capabilities.Is("kiln.abilities") && Capabilities.Is("abilities.sequences")
            && Abilities.PlaySequence(new EntityId(entity), strike, false))
            ride.StrikeRest = StrikeRestSeconds;
        ride.JumpHeld = jump;
        KeepRest(entity, ride, seconds);
    }

    private void Board(uint entity, Ride ride)
    {
        if (!ride.Body.IsAlive || ++ride.Waited > BodyWaitTicks)
        {
            End(entity, ride, ride.Body.IsAlive ? nameof(RideReason.TimedOut) : nameof(RideReason.Stale));
            return;
        }
        if (Attachments.Capture(ride.Body) is not { } body) return;
        var seat = new RideSeat(body, ride.Saddle, BoardingRange, InheritScale: true) { GroundBlows = true };
        if (RideSeats.SlotPlace(body, BackSlot) is { } rest)
        {
            seat = seat with { Slot = new RideSlot(BackSlot) { Rest = rest } };
            ride.Rest = rest;
        }
        var asked = RideSeats.Board(seat, ride.Rider);
        if (asked.Status != RideStatus.Refused) ride.Id = asked.Id;
        else if (asked.Reason != RideReason.Stale) End(entity, ride, asked.Reason.ToString());
    }

    // The chest's place at rest was read when the rider climbed on; the beast may have been getting up then, and the rider
    // would sit too high, too low or tilted for the whole ride. Read again each time it has stood still: two readings that
    // agree (one that turns on the spot or looks about moves its chest).
    private static void KeepRest(uint entity, Ride ride, double seconds)
    {
        var at = World.Position(new EntityId(entity));
        var moved = at is not { } a || ride.At is not { } b || Math.Abs(a.X - b.X) + Math.Abs(a.Y - b.Y) + Math.Abs(a.Z - b.Z) > 0.005;
        ride.At = at;
        if (moved || ride.StrikeRest > 0)
        {
            ride.Still = 0;
            ride.NextLook = StillSeconds;
            ride.Seen = null;
            return;
        }
        ride.Still += seconds;
        if (ride.Still < ride.NextLook || ride.Still > GiveUpSeconds) return;
        ride.NextLook = ride.Still + LookAgainSeconds;
        if (Attachments.Capture(ride.Body) is not { } body || RideSeats.SlotPlace(body, BackSlot) is not { } rest) return;
        var agree = ride.Seen is { } seen && Same(seen, rest, 0.01f, 1.5f);
        ride.Seen = rest;
        if (!agree) return;
        ride.NextLook = double.MaxValue;  // until it has moved
        if (ride.Rest is { } old && Same(old, rest, 0.05f, 4f)) return;
        if (RideSeats.SetSlot(ride.Id, new RideSlot(BackSlot) { Rest = rest }, TimeSpan.FromSeconds(0.3)).Reason == RideReason.None)
            ride.Rest = rest;
    }

    private static bool Same(AttachmentOffset a, AttachmentOffset b, float metres, float degrees) =>
        Vector3.Distance(a.Position, b.Position) < metres
        && Math.Abs(Quaternion.Dot(Quaternion.Normalize(a.Orientation), Quaternion.Normalize(b.Orientation))) > MathF.Cos(degrees * MathF.PI / 360);

    private void GetOff(uint entity, Ride ride)
    {
        if (ride.Id == default) End(entity, ride, nameof(RideReason.Voluntary));
        else RideSeats.End(ride.Id);
    }

    private void End(uint entity, Ride ride, string reason)
    {
        _rides.Remove(entity);
        if (ride.Sit is { } sit) ActorAnimations.Release(sit);
        Tell(entity, ride, "ended", reason);
    }

    private void Tell(uint entity, Ride ride, string state, string reason) =>
        _changed?.Publish(JsonSerializer.SerializeToElement(new { entity, rider = ride.Rider.Value, state, reason }));
}
