/* Camera reprojection shared by the OpenGL 2 and Vulkan scene passes. */
typedef struct {
	viewParms_t previous;
	int time;
	int64_t sampledAt;
} ovaCameraMotion_t;

static void OVA_CameraMotion( ovaCameraMotion_t *history, const viewParms_t *view, int time, int64_t sampledAt, float exposureMs, qboolean cameraCut,
	float transform[16], vec3_t projection )
{
	const viewParms_t *previous = &history->previous;
	static const int order[] = { 1, 2, 0 };
	static const float sign[] = { -1.0f, 1.0f, 1.0f };
	const int64_t sceneElapsed = (int64_t)time - history->time;
	const int64_t elapsed = sampledAt - history->sampledAt;
	int row, col;
	vec3_t movement;

	Com_Memset( transform, 0, 16 * sizeof(*transform) );
	projection[0] = view->projectionMatrix[0];
	projection[1] = view->projectionMatrix[5];
	projection[2] = 0.0f;
	VectorSubtract( view->or.origin, previous->or.origin, movement );
	if ( !cameraCut && (int64_t)view->frameCount - previous->frameCount == 1 && history->sampledAt > 0 &&
	     elapsed > 0 && elapsed <= 50000 && sceneElapsed >= 0 && sceneElapsed <= 50 &&
	     view->viewportX == previous->viewportX && view->viewportY == previous->viewportY &&
	     view->viewportWidth == previous->viewportWidth && view->viewportHeight == previous->viewportHeight &&
	     projection[0] == previous->projectionMatrix[0] && projection[1] == previous->projectionMatrix[5] &&
	     projection[0] > 0.0f && projection[1] > 0.0f &&
	     VectorLengthSquared( movement ) < Square(64.0f) &&
	     DotProduct( view->or.axis[0], previous->or.axis[0] ) > 0.9f &&
	     DotProduct( view->or.axis[1], previous->or.axis[1] ) > 0.9f &&
	     (VectorLengthSquared( movement ) > 0.0f ||
	      !VectorCompare( view->or.axis[0], previous->or.axis[0] ) ||
	      !VectorCompare( view->or.axis[1], previous->or.axis[1] )) ) {
		for ( row = 0; row < 3; ++row ) {
			const float *axis = previous->or.axis[order[row]];
			for ( col = 0; col < 3; ++col )
				transform[col * 4 + row] = DotProduct( view->or.axis[order[col]], axis ) * sign[col] * sign[row];
			transform[12 + row] = DotProduct( movement, axis ) * sign[row];
		}
		transform[15] = 1.0f;
		projection[2] = exposureMs * 1000.0f / elapsed;
	}
	history->previous = *view;
	history->time = time;
	history->sampledAt = sampledAt;
}
