// owner.frag — владелец отрезка в карту владельцев (R32UI), M9.4, ADR-0011.
precision highp float;
precision highp int;

flat in uint v_owner;
layout(location = 0) out uint o_owner;

void main()
{
    o_owner = v_owner;
}
