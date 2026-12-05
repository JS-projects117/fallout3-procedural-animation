"""Game-only diagnostic client. Never launches a game or emits desktop input."""
import argparse
import json
import math
import os
from pathlib import Path
import time
import uuid

OPERATIONS = ("status", "stop", "move_forward", "move_backward", "move_left", "move_right", "load_test_save", "ack_test_notice")

def command_text(request_id, operation, speed=0., duration=0.):
    if not request_id.isdecimal() or len(request_id)>18:
        raise ValueError("request id must be at most 18 decimal digits")
    if operation not in OPERATIONS:
        raise ValueError("unsupported operation")
    if not math.isfinite(speed) or not math.isfinite(duration):
        raise ValueError("non-finite command")
    if operation.startswith("move_"):
        if speed != 0 or not 0 < duration <= 5:
            raise ValueError("movement uses native game speed (speed=0) and duration (0,5] seconds")
    elif speed or duration:
        raise ValueError("status/stop do not accept movement parameters")
    return f"v1 {request_id} {operation} {speed:.6f} {duration:.6f}\n"

def send(directory, operation, speed=0., duration=0., timeout=6.):
    request_id=str(time.time_ns()//1000)
    text=command_text(request_id,operation,speed,duration)
    directory=Path(directory)
    if not directory.is_dir():
        raise RuntimeError("Game interface unavailable. Enable Diagnostics/TestControl in the plugin and start the game manually.")
    # Exclusive writer guard prevents two clients from overwriting pending work.
    guard=directory/"client.lock"
    fd=os.open(guard,os.O_CREAT|os.O_EXCL|os.O_WRONLY)
    temporary=directory/("request-"+uuid.uuid4().hex+".tmp")
    try:
        os.close(fd)
        pending=directory/"command.txt"
        if pending.exists():
            raise RuntimeError("A command is already pending; no command was overwritten.")
        temporary.write_text(text,encoding="ascii")
        temporary.rename(pending)
    finally:
        temporary.unlink(missing_ok=True)
        guard.unlink(missing_ok=True)
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        try:
            reply=json.loads((directory/"status.json").read_text())
            if str(reply.get("id"))==request_id:
                return reply
        except (FileNotFoundError,json.JSONDecodeError,PermissionError):
            pass
        time.sleep(.05)
    raise TimeoutError("No matching acknowledgement. The game may be paused or not updating; do not assume the command executed.")

def startup_suite(directory):
    """Repeat idle-to-move requests; leave all animation and collision to Fallout."""
    results=[]
    try:
        for operation in ("move_forward", "move_backward", "move_left", "move_right"):
            time.sleep(2.)
            reply=send(directory,operation,duration=1.)
            results.append(reply)
            if not reply.get("active"):
                raise RuntimeError("Movement was not started: "+str(reply.get("reason")))
            request_id=str(reply["id"])
            deadline=time.monotonic()+4
            while time.monotonic()<deadline:
                try:
                    current=json.loads((Path(directory)/"status.json").read_text())
                    if str(current.get("id"))!=request_id:
                        raise RuntimeError("Another command replaced this test")
                    if not current.get("active"):
                        results.append(current)
                        if current.get("status")!="completed":
                            raise RuntimeError("Test stopped: "+str(current.get("reason")))
                        if current.get("synthetic_queries",0)<=reply.get("synthetic_queries",0):
                            raise RuntimeError("Native movement queries did not consume the test; completion alone is not movement evidence")
                        break
                except (FileNotFoundError,json.JSONDecodeError,PermissionError):pass
                time.sleep(.05)
            else:raise TimeoutError("No movement completion acknowledgement")
    finally:
        send(directory,"stop")
    return {"status":"completed","steps":results,"note":"Inspect player-start logs to assess animation response"}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation",choices=OPERATIONS+("startup",))
    parser.add_argument("--pid",type=int,required=True)
    parser.add_argument("--speed",type=float,default=0.)
    parser.add_argument("--duration",type=float,default=0.)
    args=parser.parse_args()
    if args.pid<=0:parser.error("PID must be positive")
    folder=Path(os.environ["LOCALAPPDATA"])/"FalloutProceduralAnimation"/f"control-{args.pid}"
    try:reply=startup_suite(folder) if args.operation=="startup" else send(folder,args.operation,args.speed,args.duration)
    except (OSError,ValueError,RuntimeError,TimeoutError) as error:
        parser.exit(1,str(error)+"\n")
    print(json.dumps(reply,indent=2))
    if reply.get("status") in ("rejected","error","failed"):raise SystemExit(2)

if __name__=="__main__":main()
