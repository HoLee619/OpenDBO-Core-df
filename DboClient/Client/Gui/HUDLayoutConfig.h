struct ComponentRect
{
	RwInt32 left;
	RwInt32 top;
	RwInt32 width;
	RwInt32 height;
	RwInt32 bottom;

	ComponentRect() : left(0), top(0), width(0), height(0), bottom(0) {}
	ComponentRect(RwInt32 l, RwInt32 t, RwInt32 w, RwInt32 h) : left(l), top(t), width(w), height(h), bottom(t + h) {}
	
	CRectangle ToRectangle() const
	{
		CRectangle rect;
		rect.SetRectWH(left, top, width, height);
		return rect;
	}
};
