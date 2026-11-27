"""Build, freeze and verify the Sonne night-sky host in the shared x64 build."""
import argparse
import rt_stage_e2 as e2
import rt_stage_e

ART=e2.ART.parent/"rt_stage_x"
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=["build","tests","freeze"])
    parser.add_argument("--destination",choices=["host","host-filtered"],default="host")
    args=parser.parse_args()
    ART.mkdir(exist_ok=True)
    e2.ART=ART
    if args.action=="build":e2.build()
    elif args.action=="freeze":e2.freeze(e2.HOST,ART/args.destination)
    else:
        rt_stage_e.ART=ART
        raise SystemExit(rt_stage_e.execute_action(args))
if __name__=="__main__":
    main()

