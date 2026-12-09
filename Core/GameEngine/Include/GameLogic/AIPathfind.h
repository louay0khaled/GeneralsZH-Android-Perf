/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// AIPathfind.h
// AI pathfinding system
// Author: Michael S. Booth, October 2001

#pragma once

#include <vector>

#include "Common/GameType.h"
#include "Common/GameMemory.h"
#include "Common/Snapshot.h"
//#include "GameLogic/Locomotor.h"	// no, do not include this, unless you like long recompiles
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/GameLogic.h"

class Bridge;
class Object;
class Weapon;
class PathfindZoneManager;
class PathfindCell;
class FlowFieldEngine;

// How close is close enough when moving.

#define PATHFIND_CLOSE_ENOUGH 1.0f
#define PATH_MAX_PRIORITY 0x7FFFFFFF

#define INFANTRY_MOVES_THROUGH_INFANTRY

#if !RETAIL_COMPATIBLE_PATHFINDING
#undef RETAIL_COMPATIBLE_PATHFINDING_ALLOCATION
#endif

  typedef UnsignedShort zoneStorageType;


//----------------------------------------------------------------------------------------------------------

/**
 * PathNodes are used to create a final Path to return from the
 * pathfinder.  Note that these are not used during the A* search.
 */
class PathNode : public MemoryPoolObject
{
public:
	PathNode();

	Coord3D *getPosition() { return &m_pos; }			///< return position of this node
	const Coord3D *getPosition() const { return &m_pos; }			///< return position of this node
	void setPosition( const Coord3D *pos ) { m_pos = *pos; }	///< set the position of this path node

	const Coord3D *computeDirectionVector();			///< compute direction to next node

	PathNode *getNext() { return m_next; }				///< return next node in the path
	PathNode *getPrevious() { return m_prev; }		///< return previous node in the path
	const PathNode *getNext() const { return m_next; }				///< return next node in the path
	const PathNode *getPrevious() const { return m_prev; }		///< return previous node in the path

	PathfindLayerEnum getLayer() const { return m_layer; }				///< return layer of this node.
	void setLayer( PathfindLayerEnum layer ) { m_layer = layer; }	///< set the layer of this path node

	void setNextOptimized( PathNode *node );

	PathNode *getNextOptimized(Coord2D* dir = nullptr, Real* dist = nullptr)  	///< return next node in optimized path
	{
		if (dir)
			*dir = m_nextOptiDirNorm2D;
		if (dist)
			*dist = m_nextOptiDist2D;
		return m_nextOpti;
	}

	const PathNode *getNextOptimized(Coord2D* dir = nullptr, Real* dist = nullptr) const  	///< return next node in optimized path
	{
		if (dir)
			*dir = m_nextOptiDirNorm2D;
		if (dist)
			*dist = m_nextOptiDist2D;
		return m_nextOpti;
	}

	void setCanOptimize(Bool canOpt) { m_canOptimize = canOpt;}
	Bool getCanOptimize() const { return m_canOptimize;}

	/// given a list, prepend this node, return new list
	PathNode *prependToList( PathNode *list );

	/// given a list, append this node, return new list.  slow implementation.
	/// @todo optimize this
	PathNode *appendToList( PathNode *list );

	/// given a node, append to this node
	void append( PathNode *list );

public:
	mutable Int					m_id; // Used in Path::xfer() to save & recreate the path list.

private:
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( PathNode, "PathNodePool"  );		///< @todo Set real numbers for mem alloc

	PathNode*						m_nextOpti;													///< next node in the optimized path
	PathNode*						m_next;															///< next node in the path
	PathNode*						m_prev;															///< previous node in the path
	Coord3D							m_pos;															///< position of node in space
	PathfindLayerEnum		m_layer;														///< Layer for this section.
	Bool								m_canOptimize;											///< True if this cell can be optimized out.

	Real								m_nextOptiDist2D;										///< if nextOpti is nonnull, the dist to it.
	Coord2D							m_nextOptiDirNorm2D;								///< if nextOpti is nonnull, normalized dir vec towards it.

};

// this doesn't actually seem to be a particularly useful win,
// performance-wise, so I didn't enable it. (srj)
#define NO_CPOP_STARTS_FROM_PREV_SEG

struct ClosestPointOnPathInfo
{
	Real								distAlongPath;
	Coord3D							posOnPath;
	PathfindLayerEnum		layer;
	// GeneralsX @performance Muse 09/12/2026 Flow-field steering (Reforged
	// v5.0.0): how far ahead the route bends and how sharp the bend is, so
	// a follower can start its turn before the corner. Classic paths leave
	// both at their defaults; only flow samples fill them.
	Real								bendDist = 0.0f;
	Real								bendCos = 1.0f;
};

/**
 * This class encapsulates a "path" returned by the Pathfinder.
 */
class Path : public MemoryPoolObject, public Snapshot
{
public:
	Path();

	PathNode *getFirstNode() { return m_path; }
	PathNode *getLastNode() { return m_pathTail; }

	void updateLastNode( const Coord3D *pos );

	void prependNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the head of the path
	void appendNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the end of the path
	void setBlockedByAlly(Bool blocked) {m_blockedByAlly = blocked;}
	Bool getBlockedByAlly() {return m_blockedByAlly;}
	// GeneralsX @performance Muse 09/12/2026 A partial path ends at the
	// closest cell a capped search reached, short of its destination; the
	// unit follows it and a continuation search refines the rest en route
	// (AIUpdateInterface::schedulePartialContinuation), so a cap can never
	// leave a unit with no way at all.
	void setIsPartial(Bool partial) {m_isPartial = partial;}
	Bool getIsPartial() const {return m_isPartial;}
	// GeneralsX @performance Muse 09/12/2026 Flow-field path (Reforged
	// v5.0.0): the path carries only its start and goal nodes; the route
	// itself lives in the shared field for (anchor goal cell, goal layer,
	// locomotor class), and computePointOnPath samples that field instead
	// of walking segments. One field steers every unit bound for the same
	// goal area, which is where the group-order saving comes from.
	Bool isFlowFieldPath(void) const { return m_isFlowFieldPath; }
	void setFlowFieldInfo(const ICoord2D &anchorGoal, PathfindLayerEnum goalLayer, UnsignedByte locoClass)
	{
		m_isFlowFieldPath = TRUE;
		m_flowAnchorGoal = anchorGoal;
		m_flowGoalLayer = goalLayer;
		m_flowLocoClass = locoClass;
	}
	const ICoord2D &getFlowAnchorGoal(void) const { return m_flowAnchorGoal; }
	PathfindLayerEnum getFlowGoalLayer(void) const { return m_flowGoalLayer; }
	UnsignedByte getFlowLocoClass(void) const { return m_flowLocoClass; }
	void optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked );			///< Optimize the path to discard redundant nodes

	void optimizeGroundPath( Bool crusher, Int diameter );			///< Optimize the ground path to discard redundant nodes

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void computePointOnPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D& pos, ClosestPointOnPathInfo& out);

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void peekCachedPointOnPath( Coord3D& pos ) const {pos = m_cpopOut.posOnPath;}

	/// Given a flight path, compute the distance to goal (0 if we are past it) & return the goal pos.
	Real computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos );

	/// Given a location, return closest location on path, and along-path dist to end as function result
	void markOptimized() {m_isOptimized = true;}

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	enum {MAX_CPOP=20};			///< Max times we will return the cached cpop.
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Path, "PathPool" );							///< @todo Set real numbers for mem alloc

	PathNode*		m_path;															///< The list of PathNode objects that define the path
	PathNode*		m_pathTail;
	Bool				m_isOptimized;											///< True if the path has been optimized
	Bool				m_blockedByAlly;										///< An ally needs to move off of this path.
	Bool				m_isPartial;												///< Ends short of the destination (capped search); a continuation refines it.
	// caching info for computePointOnPath.
	Bool										m_cpopValid;
	Int											m_cpopCountdown;				///< We only return the same cpop MAX_CPOP times.  It is occasionally possible to get stuck.
	Coord3D									m_cpopIn;
	ClosestPointOnPathInfo	m_cpopOut;
	const PathNode*					m_cpopRecentStart;
	Bool										m_isFlowFieldPath;	///< Steered by a shared flow field, not by its nodes.
	ICoord2D								m_flowAnchorGoal;		///< The field's quantized goal cell.
	PathfindLayerEnum				m_flowGoalLayer;
	UnsignedByte						m_flowLocoClass;
};

//----------------------------------------------------------------------------------------------------------

// See GameType.h for
// enum {LAYER_INVALID = 0, LAYER_GROUND = 1, LAYER_TOP=2 };

// Fits in 4 bits for now
enum {MAX_WALL_PIECES = 128};

class PathfindCellInfo
{
	friend class PathfindCell;
public:
#if RETAIL_COMPATIBLE_PATHFINDING
	static void forceCleanPathFindCellInfos();
#endif
	static void allocateCellInfos();
	static void releaseCellInfos();

	static PathfindCellInfo * getACellInfo(PathfindCell *cell, const ICoord2D &pos);
	static void releaseACellInfo(PathfindCellInfo *theInfo);

protected:
	static PathfindCellInfo *s_infoArray;
	static PathfindCellInfo *s_firstFree;							///<


	PathfindCellInfo *m_nextOpen, *m_prevOpen;						///< for A* "open" list, shared by closed list

	PathfindCellInfo *m_pathParent;												///< "parent" cell from pathfinder
	PathfindCell *m_cell;															///< Cell this info belongs to currently.

	UnsignedShort m_totalCost, m_costSoFar;	///< cost estimates for A* search

	/// have to include cell's coordinates, since cells are often accessed via pointer only
	ICoord2D m_pos;

	ObjectID m_goalUnitID; ///< The objectID of the ground unit whose goal this is.
	ObjectID m_posUnitID;  ///< The objectID of the ground unit that is occupying this cell.
	ObjectID m_goalAircraftID; ///< The objectID of the aircraft whose goal this is.

	ObjectID m_obstacleID;	///< the object ID who overlaps this cell

	UnsignedInt m_isFree:1;
	UnsignedInt m_blockedByAlly:1;///< True if this cell is blocked by an allied unit.
	UnsignedInt m_obstacleIsFence:1;///< True if occupied by a fence.
	UnsignedInt m_obstacleIsTransparent:1;///< True if obstacle is transparent (undefined if obstacleid is invalid)
	/// @todo Do we need both mark values in this cell?  Can't store a single value and compare it?
	UnsignedInt m_open:1;													///< place for marking this cell as on the open list
	UnsignedInt m_closed:1;												///< place for marking this cell as on the closed list
};

// TheSuperHackers @info The PathfindCellList class acts as a new management class for the pathfindcell open and closed lists
class PathfindCellList
{
	friend class PathfindCell;

public:
	PathfindCellList() : m_head(nullptr), m_tail(nullptr) {}

#if RETAIL_COMPATIBLE_PATHFINDING
	void reset(PathfindCell* newHead = nullptr) { m_head = newHead; m_tail = nullptr; }
#else
	void reset() { m_head = nullptr; m_tail = nullptr; }
#endif

	PathfindCell* getHead() const { return m_head; }

	Bool empty() const { return m_head == nullptr; }

	Bool canReverseSort(PathfindCell& currentCell) const;

private:
	PathfindCell* m_head;
	PathfindCell* m_tail;
};

/**
 * This represents one cell in the pathfinding grid.
 * These cells categorize the world into idealized cellular states,
 * and are also used for efficient A* pathfinding.
 * @todo Optimize memory usage of pathfind grid.
 */
class PathfindCell
{
public:

	enum CellType
	{
		CELL_CLEAR		= 0x00,									///< clear, unobstructed ground
		CELL_WATER		= 0x01,									///< water area
		CELL_CLIFF		= 0x02,									///< steep altitude change
		CELL_RUBBLE		= 0x03,									///< Cell is occupied by rubble.
		CELL_OBSTACLE	= 0x04,									///< Occupied by a structure
		CELL_BRIDGE_IMPASSABLE = 0x05,				///< Piece of a bridge that is impassable.
		CELL_IMPASSABLE = 0x06								///< Just plain impassable except for aircraft.
	};

	enum CellFlags
	{
		NO_UNITS		= 0x00,						///< No units in this cell.
		UNIT_GOAL		= 0x01,						///< A unit is heading to this cell.
		UNIT_PRESENT_MOVING	= 0x02,		///< A unit is moving through this cell.
		UNIT_PRESENT_FIXED	= 0x03,		///< A unit is stationary in this cell.
		UNIT_GOAL_OTHER_MOVING	= 0x05		///< A unit is moving through this cell, and another unit has this as it's goal.
	};

	/// reset the cell
	void reset();

	PathfindCell();
	~PathfindCell();

	Bool setTypeAsObstacle( Object *obstacle, Bool isFence, const ICoord2D &pos );				///< flag this cell as an obstacle, from the given one
	Bool removeObstacle( Object *obstacle );				///< unflag this cell as an obstacle, from the given one
	void setType( CellType type );	///< set the cell type
	CellType getType() const { return (CellType)m_type; }				///< get the cell type
	CellFlags getFlags() const { return (CellFlags)m_flags; }				///< get the cell type
	// GeneralsX @performance Muse 09/12/2026 Flow fields price a step onto
	// a road cell at half cost for vehicles (Reforged v5.0.0), so the cell
	// carries whether its center lies on a driven road (stampRoads).
	Bool isRoad(void) const {return m_road != 0;}
	void setRoad(Bool road) {m_road = road ? 1 : 0;}
	Bool isAircraftGoal() const {return m_aircraftGoal != 0;}

	Bool isObstaclePresent( ObjectID objID ) const;					///< return true if the given object ID is registered as an obstacle in this cell
#if RETAIL_COMPATIBLE_PATHFINDING_ALLOCATION
	// TheSuperHackers @info isObstructionInvalid() and clearObstruction() only used during retail compatible pathfinding failover cleanup
	Bool isObstructionInvalid() const { return m_obstacleID != INVALID_ID && m_info == nullptr && (m_type == CELL_OBSTACLE || m_type == CELL_IMPASSABLE); }
	void clearObstruction() { m_type = CELL_CLEAR; m_obstacleID = INVALID_ID; m_obstacleIsFence = false; m_obstacleIsTransparent = false; }
#endif

	inline Bool isObstacleTransparent() const;
	inline Bool isObstacleFence() const;

	/// Return estimated cost from given cell to reach goal cell
	UnsignedInt costToGoal( PathfindCell *goal );

	UnsignedInt costToHierGoal( PathfindCell *goal );

	UnsignedInt costSoFar( PathfindCell *parent );

#if RETAIL_COMPATIBLE_PATHFINDING
	// Forward insertion sort that is 100% retail compatible
	void forwardInsertionSortRetailCompatible(PathfindCellList& list);
#endif

	// Forward insertion sort, in ascending cost order
	void forwardInsertionSort(PathfindCellList& list);

	// Reverse insertion sort, in ascending cost order
	void reverseInsertionSort(PathfindCellList& list);

	/// put self on "open" list in ascending cost order
	void putOnSortedOpenList( PathfindCellList &list );

	/// remove self from "open" list
	void removeFromOpenList( PathfindCellList &list );

	/// put self on "closed" list, return new list
	void putOnClosedList( PathfindCellList &list );

	/// remove self from "closed" list
	void removeFromClosedList( PathfindCellList &list );

	/// remove all cells from closed list.
	static Int releaseClosedList( PathfindCellList &list );

	/// remove all cells from closed list.
	static Int releaseOpenList( PathfindCellList &list );

	inline PathfindCell *getNextOpen() {return m_info->m_nextOpen?m_info->m_nextOpen->m_cell: nullptr;}
	inline PathfindCell *getPrevOpen() {return m_info->m_prevOpen?m_info->m_prevOpen->m_cell: nullptr;}

	inline UnsignedShort getXIndex() const {return m_info->m_pos.x;}
	inline UnsignedShort getYIndex() const {return m_info->m_pos.y;}

	inline Bool isBlockedByAlly() const;
	inline void setBlockedByAlly(Bool blocked);

	inline Bool getOpen() const {return m_info->m_open;}
	inline Bool getClosed() const {return m_info->m_closed;}
	inline UnsignedInt getCostSoFar() const {return m_info->m_costSoFar;}
	inline UnsignedInt getTotalCost() const {return m_info->m_totalCost;}

	inline UnsignedInt getTotalCostDifference(PathfindCell& other) const;

	inline void setCostSoFar(UnsignedInt cost) { if( m_info ) m_info->m_costSoFar = cost;}
	inline void setTotalCost(UnsignedInt cost) { if( m_info ) m_info->m_totalCost = cost;}

	void setParentCell(PathfindCell* parent);
	void clearParentCell();
	void setParentCellHierarchical(PathfindCell* parent);
	inline PathfindCell* getParentCell() const {return m_info ? m_info->m_pathParent ? m_info->m_pathParent->m_cell : nullptr : nullptr;}

	Bool startPathfind( PathfindCell *goalCell );
	Bool getPinched() const {return m_pinched;}
	void setPinched(Bool pinch) {m_pinched = pinch;	}

	Bool allocateInfo(const ICoord2D &pos);
	void releaseInfo();
	Bool hasInfo() const {return m_info!=nullptr;}
	zoneStorageType getZone() const {return s_zoneSlot ? m_zoneAlt : m_zone;}
	void setZone(zoneStorageType zone) {if (s_zoneSlot) m_zoneAlt = zone; else m_zone = zone;}
	// GeneralsX @performance Muse 08/12/2026 Dual zone slots (ported from Reforged
	// v4.3.2, GPL-3.0-or-later): a zone rebuild writes the slot the game is not reading
	// and flips s_zoneSlot when it swaps, so searches keep the old zones until then.
	zoneStorageType getZoneIn(Int slot) const {return slot ? m_zoneAlt : m_zone;}
	void setZoneIn(Int slot, zoneStorageType zone) {if (slot) m_zoneAlt = zone; else m_zone = zone;}
	void clearZone() {m_zone = 0; m_zoneAlt = 0;}
	static Int s_zoneSlot;		///< which of the two zone slots the game reads
	void setGoalUnit(ObjectID unit, const ICoord2D &pos );
	void setGoalAircraft(ObjectID unit, const ICoord2D &pos );
	void setPosUnit(ObjectID unit, const ICoord2D &pos );
	inline ObjectID getGoalUnit() const {ObjectID id = m_info?m_info->m_goalUnitID:INVALID_ID; return id;}
	inline ObjectID getGoalAircraft() const {ObjectID id = m_info?m_info->m_goalAircraftID:INVALID_ID; return id;}
	inline ObjectID getPosUnit() const {ObjectID id = m_info?m_info->m_posUnitID:INVALID_ID; return id;}

	inline ObjectID getObstacleID() const;

	void setLayer( PathfindLayerEnum layer ) { m_layer = layer; }	///< set the cell layer
	PathfindLayerEnum getLayer() const { return (PathfindLayerEnum)m_layer; }				///< get the cell layer

	void setConnectLayer( PathfindLayerEnum layer ) { m_connectsToLayer = layer; }	///< set the cell layer	connect id
	PathfindLayerEnum getConnectLayer() const { return (PathfindLayerEnum)m_connectsToLayer; }				///< get the cell layer connect id

private:
	PathfindCellInfo *m_info;
	ObjectID m_obstacleID;	                  ///< the object ID who overlaps this cell
	UnsignedInt m_blockedByAlly : 1;          ///< True if this cell is blocked by an allied unit.
	UnsignedInt m_obstacleIsFence : 1;        ///< True if occupied by a fence.
	UnsignedInt m_obstacleIsTransparent : 1;  ///< True if obstacle is transparent (undefined if obstacleid is invalid)

	zoneStorageType m_zone : 14;              ///< Zone. Each zone is a set of adjacent terrain type.  If from & to in the same zone, you can successfully pathfind.  If not,
	                                          /// you still may be able to if you can cross multiple terrain types.
	zoneStorageType m_zoneAlt : 14;           ///< The other zone slot: a rebuild in progress writes here (see s_zoneSlot).
	UnsignedShort m_aircraftGoal : 1;         ///< This is an aircraft goal cell.
	UnsignedShort m_pinched : 1;              ///< This cell is surrounded by obstacle cells.
	UnsignedByte m_type : 4;                  ///< what type of cell terrain this is.
	UnsignedByte m_flags : 4;                 ///< what type of units are in or moving through this cell.
	UnsignedByte m_connectsToLayer : 4;       ///< This cell can pathfind onto this layer, if > LAYER_TOP.
	UnsignedByte m_layer : 4;                 ///< Layer of this cell.
	UnsignedInt m_road : 1;						///< This cell's center lies on a driven road.
};

typedef PathfindCell *PathfindCellP;


// how close a unit has to be in z to interact with the layer.
#define LAYER_Z_CLOSE_ENOUGH_F 10.0f
/**
 * This class represents a bridge in the map. This is effectively
 * a sub-rectangle of the big pathfind map.
 */
class PathfindLayer
{
public:
	PathfindLayer();
	~PathfindLayer();
public:
	void reset();
	Bool init(Bridge *theBridge, PathfindLayerEnum layer);
	void allocateCells(const IRegion2D *extent);
	void allocateCellsForWallLayer(const IRegion2D *extent, ObjectID *wallPieces, Int numPieces);
	void classifyCells();
	void classifyWallCells(ObjectID *wallPieces, Int numPieces);
	Bool setDestroyed(Bool destroyed);
	Bool isUnused(); // True if it doesn't contain a bridge.
	Bool isDestroyed() {return m_destroyed;} // True if it has been destroyed.
	PathfindCell *getCell(Int x, Int y);
	Int getZone() {return m_zone;}
	void setZone(Int zone) {m_zone = zone;}
	void applyZone(); // Propagates m_zone to all cells.
	void getStartCellIndex(ICoord2D *start) {*start = m_startCell;}
	void getEndCellIndex(ICoord2D *end) {*end = m_endCell;}
	Int getOriginX(void) const { return m_xOrigin; }
	Int getOriginY(void) const { return m_yOrigin; }
	Int getWidth(void) const { return m_width; }
	Int getHeight(void) const { return m_height; }
	Bool hasCells(void) const { return m_layerCells != nullptr; }

	ObjectID getBridgeID();
	Bool connectsZones(PathfindZoneManager *zm, const LocomotorSet& locomotorSet,Int zone1, Int zone2);
	Bool isPointOnWall(ObjectID *wallPieces, Int numPieces, const Coord3D *pt);

#if defined(RTS_DEBUG)
	void doDebugIcons() ;
#endif
protected:
	void classifyLayerMapCell( Int i, Int j , PathfindCell *cell, Bridge *theBridge);
	void classifyWallMapCell( Int i, Int j, PathfindCell *cell , ObjectID *wallPieces, Int numPieces);

private:
	PathfindCell *m_blockOfMapCells;		///< Pathfinding map - contains iconic representation of the map
	PathfindCell **m_layerCells;		///< Pathfinding map indexes - contains matrix indexing into the map.
	Int m_width;		// Number of cells in x
	Int m_height;		// Number of cells in y
	Int m_xOrigin;	// Index of first cell in x
	Int m_yOrigin;	// Index of first cell in y
	ICoord2D m_startCell; // pathfind cell indexes for center cell on the from side.
	ICoord2D m_endCell; // pathfind cell indexes for center cell on the to side.

	PathfindLayerEnum m_layer;
	Int m_zone;			// Whole bridge is in same zone.
	Bridge *m_bridge; // Corresponding bridge in TerrainLogic.
	Bool m_destroyed;


};


#define PATHFIND_CELL_SIZE		10
#define PATHFIND_CELL_SIZE_F	10.0f

// GeneralsX @performance Muse 08/12/2026 Ported from Reforged v4.3.2 (GPL-3.0-or-later): one
// slot per object that can ask (queueForPath refuses a second), so this has to outnumber
// everything that paths at once. Retail 512 was under the lobby's 840-unit limit.
enum { PATHFIND_QUEUE_LEN=2048};

/* One line of units waiting for a path. The pathfinder keeps two, human players' units and
   computer players', so that a person's order is never answered after a computer army's
   hundreds of repaths (Pathfinder_servePathQueues). Ported from Reforged v4.3.2; its
   per-slot queuedFrame wait statistics are not carried (nothing in this tree reads them). */
struct PathRequestRing
{
	ObjectID ids[ PATHFIND_QUEUE_LEN ];
	Int head;  ///< the next one to answer
	Int tail;  ///< the first free slot

	void clear( void )
	{
		for( Int i = 0; i < PATHFIND_QUEUE_LEN; ++i )
			ids[ i ] = INVALID_ID;
		head = tail = 0;
	}
	Int depth( void ) const { return ( tail - head + PATHFIND_QUEUE_LEN ) % PATHFIND_QUEUE_LEN; }
	Bool isEmpty( void ) const { return head == tail; }
	ObjectID front( void ) const { return ids[ head ]; }
	Bool contains( ObjectID id ) const
	{
		for( Int slot = head; slot != tail; slot = ( slot + 1 ) % PATHFIND_QUEUE_LEN )
			if( ids[ slot ] == id )
				return TRUE;
		return FALSE;
	}
	/// FALSE when full: one slot always stays empty, so that head == tail means empty
	Bool push( ObjectID id )
	{
		const Int next = ( tail + 1 ) % PATHFIND_QUEUE_LEN;
		if( next == head )
			return FALSE;
		ids[ tail ] = id;
		tail = next;
		return TRUE;
	}
	void pop( void )
	{
		ids[ head ] = INVALID_ID;
		head = ( head + 1 ) % PATHFIND_QUEUE_LEN;
	}
};

/* The order one frame answers path requests in: human players' units first, then computer
   players' with what is left. The cap counts requests started from both lines together.
   Server::hasBudget() says whether the frame has cells left, and Server::serve( ring )
   answers ring.front() and returns FALSE when that search stopped, which leaves the unit
   at the head. Ported from Reforged v4.3.2. Returns the requests started. */
template <class Server>
Int Pathfinder_servePathQueues( PathRequestRing &human, PathRequestRing &computer, ObjectID stoppedOwner,
	Int cap, Server &server )
{
	Int started = 0;
	if( stoppedOwner != INVALID_ID && !computer.isEmpty() && computer.front() == stoppedOwner )
	{
		if( cap <= 0 || !server.hasBudget() )
			return 0;
		++started;
		if( !server.serve( computer ) )
			return started;
		computer.pop();
	}
	while( started < cap && server.hasBudget() )
	{
		PathRequestRing &ring = human.isEmpty() ? computer : human;
		if( ring.isEmpty() )
			break;
		++started;
		if( !server.serve( ring ) )
			break;
		ring.pop();
	}
	return started;
}

/* Past PATHFIND_DEEP_QUEUE waiting, a second of draining at three a frame, every
   PATHFIND_DEEP_STEP more lets a frame start one more request (processPathfindQueue), up to
   six. Reforged scales these by its dynamic game-speed tick rate; this tree has no such
   rate, so the compile-time logic rate stands in (90/30 at 30Hz, 180/60 at 60Hz). */
#define PATHFIND_DEEP_QUEUE ((Int)(3 * LOGICFRAMES_PER_SECOND))
#define PATHFIND_DEEP_STEP ((Int)(LOGICFRAMES_PER_SECOND))

/* GeneralsX @performance Muse 08/12/2026 Past PATHFIND_DEEP_QUEUE waiting, every
   PATHFIND_DEEP_STEP more lets a frame search perFrame more cells, up to
   PATHFIND_DEEP_CELLS times perFrame (ported from Reforged v4.3.2, GPL-3.0-or-later,
   where the cap is four; two here bounds one tick's search work to about twice
   PATHFIND_CELLS_PER_FRAME expansions). A search that reaches the budget stops there
   and holds the head of its line, so this is what drains a backlog of long searches.
   A person's request behind a computer's stopped search gets the most at once.
   Depth and line are game state every machine holds alike. */
enum { PATHFIND_DEEP_CELLS = 2 };
inline Int Pathfinder_queueCellBudget( Int perFrame, Int depth, Bool humanWaitsOnComputer )
{
	Int budget = perFrame;
	if( depth > PATHFIND_DEEP_QUEUE )
		budget += perFrame * ( ( depth - PATHFIND_DEEP_QUEUE ) / PATHFIND_DEEP_STEP );
	if( humanWaitsOnComputer || budget > perFrame * PATHFIND_DEEP_CELLS )
		budget = perFrame * PATHFIND_DEEP_CELLS;
	return budget;
}

struct TCheckMovementInfo;

/**
 * This class is a helper class for zone manager.  It maintains information regarding the
 * LocomotorSurfaceTypeMask equivalencies within a ZONE_BLOCK_SIZE x ZONE_BLOCK_SIZE area of
 * cells.  This is used in hierarchical pathfinding to find the best coarse path at the
 * block level.
 */
class ZoneBlock
{
public:
	ZoneBlock();
	~ZoneBlock();  // not virtual, please don't override without making virtual.  jba.

	void blockCalculateZones(	PathfindCell **map, PathfindLayer layers[], const IRegion2D &bounds, Int slot);	///< Does zone calculations, reading the cells' zones in slot.
	zoneStorageType getEffectiveZone(LocomotorSurfaceTypeMask acceptableSurfaces, Bool crusher, zoneStorageType zone) const;

	void clearMarkedPassable() {m_markedPassable = false;}
	Bool isPassable() {return m_markedPassable;}
	void setPassable(Bool pass) {m_markedPassable = pass;}

	Bool getInteractsWithBridge() const {return m_interactsWithBridge;}
	void setInteractsWithBridge(Bool interacts) {m_interactsWithBridge = interacts;}

protected:
	void allocateZones();
	void freeZones();

protected:
	ICoord2D		m_cellOrigin;

	zoneStorageType m_firstZone; // First zone in this block.
	UnsignedShort m_numZones;	 // Number of zones in this block.  If == 1, there is only one zone, and
														 // no zone equivalency arrays will be allocated.

	UnsignedShort m_zonesAllocated;
	zoneStorageType *m_groundCliffZones;
	zoneStorageType *m_groundWaterZones;
	zoneStorageType *m_groundRubbleZones;
	zoneStorageType *m_crusherZones;
	Bool					m_interactsWithBridge;
	Bool					m_markedPassable;
};
typedef ZoneBlock *ZoneBlockP;

/**
 * This class manages the zones in the map.  A zone is an area in the map that
 * is one contiguous type of terrain (clear, cliff, water, building).  If
 * a unit is in a zone, and wants to move to another location, the destination
 * zone has to be the same, or it can't get there.
 * There are equivalency tables for meta-zones.  For example, an amphibious craft can
 * travel through water and clear cells.
 */
class PathfindZoneManager
{
public:
	enum {INITIAL_ZONES = 256};
	enum {ZONE_BLOCK_SIZE = 10};	// Zones are calculated in blocks of 20x20.  This way, the raw zone numbers can be used to
	enum {UNINITIALIZED_ZONE = 0};
																// compute hierarchically between the 20x20 blocks of cells. jba.
	PathfindZoneManager();
	~PathfindZoneManager();

	void reset();

	Bool needToCalculateZones() const {return m_nextFrameToCalculateZones <= TheGameLogic->getFrame() ;} ///< Returns true if the zones need to be recalculated.
	void markZonesDirty() ; ///< Called when the zones need to be recalculated.
	void updateZonesForModify( PathfindCell **map,  PathfindLayer layers[], const IRegion2D &structureBounds, const IRegion2D &globalBounds ) ; ///< Called to recalculate an area when a structure has been removed.
	void calculateZones(	PathfindCell **map, PathfindLayer layers[], const IRegion2D &bounds);	///< Does zone calculations.
	// GeneralsX @performance Muse 08/12/2026 The same zone pass spread over several
	// ticks (ported from Reforged v4.3.2, GPL-3.0-or-later): beginRebuild takes the map,
	// stepRebuild does about cellBudget cells of work and returns TRUE on the tick the
	// new zones swap in. The budget counts cells, so every machine swaps on the same
	// tick. Until the swap, every query reads the zones from before the pass began.
	enum { REBUILD_CELLS_PER_FRAME = 4 * 65536 };	///< four passes over 65536 cells: a 256x256 map in one tick
	void beginRebuild( PathfindCell **map, PathfindLayer layers[], const IRegion2D &bounds );
	Bool stepRebuild( Int cellBudget );
	Bool isRebuilding( void ) const { return m_build.phase != BUILD_IDLE; }
	zoneStorageType getEffectiveZone(LocomotorSurfaceTypeMask acceptableSurfaces, Bool crusher, zoneStorageType zone) const;
	zoneStorageType getEffectiveTerrainZone(zoneStorageType zone) const;

	void getExtent(ICoord2D &extent) const {extent = m_zoneBlockExtent;}

	/// return zone relative the the block zone that this cell resides in.
	zoneStorageType getBlockZone(LocomotorSurfaceTypeMask acceptableSurfaces, Bool crusher, Int cellX, Int cellY, PathfindCell **map) const;
	void allocateBlocks(const IRegion2D &globalBounds);

	void clearPassableFlags();
	Bool isPassable(Int cellX, Int cellY) const;
	Bool clipIsPassable(Int cellX, Int cellY) const;
	void setPassable(Int cellX, Int cellY, Bool passable);

	void setAllPassable();

	void setBridge(Int cellX, Int cellY, Bool bridge);
	Bool interactsWithBridge(Int cellX, Int cellY) const;

private:
	void allocateZones();
	void freeZones();
	void freeBlocks();
	void allocateBuildZones();
	void freeBuildZones();

	enum BuildPhase { BUILD_IDLE, BUILD_RAW, BUILD_COLLAPSE, BUILD_BLOCKS, BUILD_HIERARCHY };
	Int rawZonesForBlockColumn( Int xBlock );	///< returns the cells it did
	void collapseRawZones( void );
	void hierarchyForColumn( Int x );
	void finishRebuild( void );

	/* Everything the pass in progress writes, apart from the cells' other zone slot: its
		own tables and zone blocks, swapped with the ones in use when it is done. Never
		saved: a loaded game recomputes zones from the classified map. */
	struct Rebuild
	{
		BuildPhase phase;
		Int slot;					///< the cells' zone slot it writes
		PathfindCell **map;
		PathfindLayer *layers;
		IRegion2D bounds;
		Int xCount, yCount;			///< zone blocks across and down
		Int cursor;					///< the block column or cell column next in this phase
		UnsignedInt maxZone;
		UnsignedInt zonesAllocated;
		zoneStorageType *groundCliffZones;
		zoneStorageType *groundWaterZones;
		zoneStorageType *groundRubbleZones;
		zoneStorageType *terrainZones;
		zoneStorageType *crusherZones;
		zoneStorageType *hierarchicalZones;
		ZoneBlock *blockOfZoneBlocks;
		ZoneBlock **zoneBlocks;
		Int layerZone[ LAYER_LAST + 1 ];
		std::vector<zoneStorageType> equivalency;	///< the raw zones' union-find
		std::vector<Int> collapsed;					///< raw zone to collapsed zone
		/* Structures that went up or came down while the pass ran. Their cells hold zone 0
			in both slots, which the rest of the pass steps round, and the swap fills them
			the way it fills them today, with updateZonesForModify. Past MAX_CHANGED the
			last box grows to hold them. */
		enum { MAX_CHANGED = 32 };
		IRegion2D changed[ MAX_CHANGED ];
		Int numChanged;
	};
	Rebuild m_build;

private:
	ZoneBlock			*m_blockOfZoneBlocks;			///< Zone blocks - Info for hierarchical pathfinding at a "blocky" level.
	ZoneBlock			**m_zoneBlocks;						///< Zone blocks as a matrix - contains matrix indexing into the map.
	ICoord2D			m_zoneBlockExtent;				///< Zone block extents. Not the same scale as the pathfind extents.

	UnsignedInt m_maxZone;								///< Max zone used. Wider than a zone: allocateZones doubles m_zonesAllocated past it.
	UnsignedInt		m_nextFrameToCalculateZones;		///< When should I recalculate, next?.
	UnsignedInt m_zonesAllocated;
	zoneStorageType *m_groundCliffZones;
	zoneStorageType *m_groundWaterZones;
	zoneStorageType *m_groundRubbleZones;
	zoneStorageType *m_terrainZones;
	zoneStorageType *m_crusherZones;
	zoneStorageType *m_hierarchicalZones;
};

/**
 * The pathfinding services interface provides access to the 3 expensive path find calls:
 * findPath, findClosestPath, and findAttackPath.
 * It is only available to units when their ai interface doPathfind method is called.
 * This allows the pathfinder to spread out the pathfinding over a number of frames
 * when a lot of units are trying to pathfind all at the same time.
 */
class PathfindServicesInterface {
public:
	virtual Path *findPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Coord3D *to )=0;	///< Find a short, valid path between given locations
	/** Find a short, valid path to a location NEAR the to location.
		This succeeds when the destination is unreachable (like inside a building).
		If the destination is unreachable, it will adjust the to point.  */
	virtual Path *findClosestPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies )=0;

	/** Find a short, valid path to a location that obj can attack victim from.  */
	virtual Path *findAttackPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )=0;

	/** Patch to the exiting path from the current position, either because we became blocked,
  or because we had to move off the path to avoid other units. */
	virtual Path *patchPath( const Object *obj, const LocomotorSet& locomotorSet,
		Path *originalPath, Bool blocked ) = 0;

	/** Find a short, valid path to a location that is away from the repulsors.  */
	virtual Path *findSafePath( const Object *obj, const LocomotorSet& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) = 0;

};

/**
 * The Pathfinding engine itself.
 */
class Pathfinder : PathfindServicesInterface, public Snapshot
{
// The following routines are private, but available through the doPathfind callback to aiInterface. jba.
private:
	virtual Path *findPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to) override;	///< Find a short, valid path between given locations
	/** Find a short, valid path to a location NEAR the to location.
		This succeeds when the destination is unreachable (like inside a building).
		If the destination is unreachable, it will adjust the to point.  */
	virtual Path *findClosestPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override;

	/** Find a short, valid path to a location that obj can attack victim from.  */
	virtual Path *findAttackPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon ) override;

	/** Find a short, valid path to a location that is away from the repulsors.  */
	virtual Path *findSafePath( const Object *obj, const LocomotorSet& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) override;

	/** Patch to the exiting path from the current position, either because we became blocked,
  or because we had to move off the path to avoid other units. */
	virtual Path *patchPath( const Object *obj, const LocomotorSet& locomotorSet,
		Path *originalPath, Bool blocked ) override;

public:
	Pathfinder();
	~Pathfinder() ;

	void reset();														///< Reset system in preparation for new map

	// --------------- inherited from Snapshot interface --------------
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	Bool clientSafeQuickDoesPathExist( const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to );  ///< Can we build any path at all between the locations	(terrain & buildings check - fast)
	Bool clientSafeQuickDoesPathExistForUI( const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to );  ///< Can we build any path at all between the locations	(terrain only - fast)
	Bool slowDoesPathExist( Object *obj, const Coord3D *from,
		const Coord3D *to, ObjectID ignoreObject=INVALID_ID );  ///< Can we build any path at all between the locations	(terrain, buildings & units check - slower)

	Bool queueForPath(ObjectID id);	 ///< The object wants to request a pathfind, so put it on the list to process.
	void processPathfindQueue(); ///< Process some or all of the queued pathfinds.
	// GeneralsX @performance Muse 08/12/2026 Public query for AIUpdate: TRUE
	// while this unit's stopped search is resumable (see m_search below).
	Bool isSearchSuspended( ObjectID id ) const { return id != INVALID_ID && m_search.owner == id && !m_search.done; }
	struct QueueServer; ///< processPathfindQueue's side of Pathfinder_servePathQueues
	Bool serveQueuedRequest( PathRequestRing &ring ); ///< Answer ring.front(); FALSE leaves it at the head.
	void forceMapRecalculation();	///< Force pathfind map recomputation. If region is given, only that area is recomputed

	/** Returns an aircraft path to the goal.  */
	Path *getAircraftPath( const Object *obj, const Coord3D *to);
	Path *findGroundPath( const Coord3D *from, const Coord3D *to, Int pathRadius,
		Bool crusher);	///< Find a short, valid path of the desired width on the ground.

	void addObjectToPathfindMap( class Object *obj );				///< Classify the given object's cells in the map
	void removeObjectFromPathfindMap( class Object *obj );	///< De-classify the given object's cells in the map

	void removeUnitFromPathfindMap( Object *obj );	///< De-classify the given mobile unit's cells in the map
	void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer);		///< Update the given mobile unit's cells in the map
	void updateAircraftGoal( Object *obj, const Coord3D *newGoalPos);		///< Update the given aircraft unit's cells in the map
	void removeGoal( Object *obj);		///< Removes the given mobile unit's goal cells in the map
	void updatePos( Object *obj, const Coord3D *newPos);		///< Update the given mobile unit's cells in the map
	void removePos( Object *obj);		///< Removes the unit's position cells from the map

	Bool moveAllies(Object *obj, Path *path);

	// NOTE - The object MUST NOT MOVE between the call to createAWall... and removeWall...
	// or BAD THINGS will happen.  jba.
	void createAWallFromMyFootprint( Object *obj ) {internal_classifyObjectFootprint(obj, true);}  // Temporarily treat this object as an obstacle.
	void removeWallFromMyFootprint( Object *obj ){internal_classifyObjectFootprint(obj, false);}   // Undo createAWallFromMyFootprint.

	Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2);

	void changeBridgeState( PathfindLayerEnum layer, Bool repaired );

	// GeneralsX @performance Muse 09/12/2026 Flow-field routing (Reforged
	// v5.0.0): findPath/findClosestPath/patchPath try a shared field first
	// and fall back to the classic searches when it cannot serve (air,
	// walls, building entries, unreachable goals, gx_noflowfield.txt).
	FlowFieldEngine *getFlowFieldEngine( void ) { return m_flowField; }
	const FlowFieldEngine *getFlowFieldEngine( void ) const { return m_flowField; }
	void noteFlowCongestion( const Coord3D &pos );
	Path *createFlowFieldPath(
		const Object *obj,
		const LocomotorSet &locomotorSet,
		const Coord3D *from,
		const Coord3D *to,
		Bool snapToClosest,
		Coord3D *adjustedTo
	);
	Bool sampleFlowField(
		const Object *obj,
		const Coord3D &unitPos,
		PathfindLayerEnum unitLayer,
		const Coord3D &exactGoalPos,
		const ICoord2D &anchorGoal,
		PathfindLayerEnum goalLayer,
		UnsignedByte locoClass,
		ClosestPointOnPathInfo &out,
		Bool *deferred = nullptr		///< set when the unit's field waits for a later frame's build budget
	);

	// Clearance is a chamfer distance to the nearest impassable cell (5 per
	// orthogonal step, 7 per diagonal, ceiling 60 = twelve cells): the flow
	// field's vehicle wall band and medial charge read it, so it is rebuilt
	// when structures change, throttled to once a second of game time.
	enum { PF_CLEARANCE_ORTHO = 5, PF_CLEARANCE_DIAG = 7, PF_CLEARANCE_MAX = 60 };
	void buildClearance( void );
	void markClearanceDirty( void ) { m_clearanceDirty = true; }
	void updateClearanceIfDirty( void );
	void stampRoads( void );	///< Mark cells whose center lies on a driven road (flow fields price them at half cost).

	Bool findBrokenBridge(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID *bridgeID);

	void newMap();

	PathfindCell *getCell( PathfindLayerEnum layer, Int x, Int y );							///< Return the cell at grid coords (x,y)
	PathfindCell *getCell( PathfindLayerEnum layer, const Coord3D *pos );				///< Given a position, return associated grid cell
	PathfindCell *getClippedCell( PathfindLayerEnum layer, const Coord3D *pos );				///< Given a position, return associated grid cell
	void clip(Coord3D *from, Coord3D *to);
	Bool worldToCell( const Coord3D *pos, ICoord2D *cell );	///< Given a world position, return grid cell coordinate

	const ICoord2D *getExtent() const {return &m_extent.hi;}

	void setIgnoreObstacleID( ObjectID objID );					///< if non-zero, the pathfinder will ignore the given obstacle

	Bool validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindCell *toCell, PathfindCell *fromCell = nullptr );		///< Return true if given position is a valid movement location
	Bool validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, Int x, Int y );					///< Return true if given position is a valid movement location
	Bool validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, const Coord3D *pos );		///< Return true if given position is a valid movement location
	Bool validMovementTerrain( PathfindLayerEnum layer, const Locomotor* locomotor, const Coord3D *pos );		///< Return true if given position is a valid movement location

	Locomotor* chooseBestLocomotorForPosition(PathfindLayerEnum layer,  LocomotorSet* locomotorSet, const Coord3D* pos );

	Bool isViewBlockedByObstacle(const Object* obj, const Object* objOther);	///< Return true if the straight line between the given points contains any obstacle, and thus blocks vision

	Bool isAttackViewBlockedByObstacle(const Object* obj, const Coord3D& attackerPos,  const Object* victim, const Coord3D& victimPos);	///< Return true if the straight line between the given points contains any obstacle, and thus blocks vision

	Bool isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		PathfindLayerEnum layer, const Coord3D& startWorld, const Coord3D& endWorld,
		Bool blocked, Bool allowPinched );	///< Return true if the straight line between the given points is passable

	// GeneralsX @performance Muse 09/12/2026 TRUE while every optimized segment
	// of path is still line-passable for obj under the current grid; the
	// repath-suppression gates use it to tell a transient unit block (wait,
	// separation handles it) from a path the grid itself invalidated.
	Bool isPathStillPassable( const Object *obj, Path *path );

	void moveAlliesAwayFromDestination( Object *obj,const Coord3D& destination);

	Bool isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer,
		const Coord3D& endWorld, Int pathDiameter);	///< Return true if the straight line between the given points is passable

	// for debugging
	const Coord3D *getDebugPathPosition();
	void setDebugPathPosition( const Coord3D *pos );
	Path *getDebugPath();
	void setDebugPath( Path *debugpath );

#if RETAIL_COMPATIBLE_PATHFINDING
	void forceCleanCells();
#endif
	void cleanOpenAndClosedLists();

	// Adjusts the destination to a spot near dest that is not occupied by other units.
	Bool adjustDestination(Object *obj, const LocomotorSet& locomotorSet,
		Coord3D *dest, const Coord3D *groupDest=nullptr);

	// Adjusts the destination to a spot near dest for landing that is not occupied by other units.
	Bool adjustToLandingDestination(Object *obj, Coord3D *dest);

	// Adjusts the destination to a spot that can attack target that is not occupied by other units.
	Bool adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos,
		const Weapon *weapon, Coord3D *dest);

	// Adjusts destination to a spot near dest that is possible to path to.
	Bool adjustToPossibleDestination(Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest);

	void snapPosition(Object *obj, Coord3D *pos); // Snaps the current position to it's grid location.
	void snapClosestGoalPosition(Object *obj, Coord3D *pos); // Snaps the current position to a good goal position.
	Bool goalPosition(Object *obj, Coord3D *pos); // Returns the goal position on the grid.

	PathfindLayerEnum addBridge(Bridge *theBridge); // Adds a bridge layer, and returns the layer id.

	void addWallPiece(Object *wallPiece); // Adds a wall piece.
	void removeWallPiece(Object *wallPiece);  // Removes a wall piece.
	Real getWallHeight() {return m_wallHeight;}
	Bool isPointOnWall(const Coord3D *pos);

	void updateLayer(Object *obj, PathfindLayerEnum layer); ///< Updates object's layer.

	static void classifyMapCell( Int x, Int y, PathfindCell *cell);					///< Classify the given map cell
	Int clearCellForDiameter( Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter );		///< Return true if given position is a valid movement location

protected:
	virtual Path *internalFindPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to);	///< Find a short, valid path between given locations
	// GeneralsX @performance Muse 08/12/2026 Resumable main search (ported from
	// Reforged v4.3.2, GPL-3.0-or-later): continueFindPath is internalFindPath's A*
	// loop from wherever it last stopped; closeSearch ends it and returns its lists;
	// dropSuspendedSearch discards a stopped search nobody will claim;
	// settleSuspendedSearch finishes one now (past the budget) because another
	// search is about to use the lists, keeping the answer for its unit's next turn.
	Path *continueFindPath( Object *obj, const LocomotorSet& locomotorSet, Bool mayStop );
	void closeSearch( void );
	void dropSuspendedSearch( void );
	void settleSuspendedSearch( void );

	Path *findHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to, Bool crusher);
	Path *findClosestHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to, Bool crusher);
	Path *internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from, const Coord3D *to, Bool crusher, Bool closestOK);
	void processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &deltaPathfindCell,
																PathfindCell *parentCell,
																PathfindCell *goalCell, zoneStorageType parentZone,
																zoneStorageType *examinedZones, Int &numExZones,
																Bool crusher, Int &cellCount);
	Bool checkForAdjust(Object *, const LocomotorSet& locomotorSet, Bool isHuman, Int cellX, Int cellY,
		PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest, const Coord3D *groupDest) ;
	Bool checkForLanding(Int cellX, Int cellY,
		PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest) ;
	Bool checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon,
																const Object *victim, const Coord3D *victimPos,
																Int iRadius, Bool center,Coord3D *dest) ;
	Bool checkForPossible(Bool isCrusher, Int fromZone,  Bool center, const LocomotorSet& locomotorSet,
		Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle) ;
	void getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center);
	void adjustCoordToCell(Int cellX, Int cellY, Bool centerInCell, Coord3D &pos, PathfindLayerEnum layer);
	Bool checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell);
	Bool checkForMovement(const Object *obj, TCheckMovementInfo &info);
	Bool segmentIntersectsTallBuilding(const PathNode *curNode, PathNode *nextNode,
		ObjectID ignoreBuilding, Coord3D *insertPos1, Coord3D *insertPos2, Coord3D *insertPos3);	///< Return true if the straight line between the given points intersects a tall building.
	Bool circleClipsTallBuilding(const Coord3D *from, const Coord3D *to, Real radius, ObjectID ignoreBuilding, Coord3D *adjustTo);	///< Return true if the circle at the end of the line between the given points intersects a tall building.

	enum {NO_ATTACK=0};
	Int examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell,
										const LocomotorSet& locomotorSet, Bool isHumanPlayer,
										Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
										const Object *obj, Int attackDistance);

	Int checkPathCost(Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Coord3D *to);

	void tightenPath(Object *obj, const LocomotorSet& locomotorSet, Coord3D *from,
		const Coord3D *to);

	/**
		return 0 to continue iterating the line, nonzero to terminate the iteration.
		the nonzero result will be returned as the result of iterateCellsAlongLine().
		iterateCellsAlongLine will return zero if it completes.
	*/
	typedef Int (*CellAlongLineProc)(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	Int iterateCellsAlongLine(const Coord3D& startWorld, const Coord3D& endWorld,
		PathfindLayerEnum layer, CellAlongLineProc proc, void* userData);

	Int iterateCellsAlongLine(const ICoord2D &start, const ICoord2D &end,
		PathfindLayerEnum layer, CellAlongLineProc proc, void* userData);

	static Int linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int lineBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
 	static Int examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
 	static Int groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
 	static Int moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);

	static Int segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);

	void classifyMap();					///< Classify all cells in grid as obstacles, etc
	void classifyObjectFootprint( Object *obj, Bool insert );	/** Classify the cells under the given object
																																If 'insert' is true, object is being added
																																If 'insert' is false, object is being removed */
	void internal_classifyObjectFootprint( Object *obj, Bool insert );	/** Classify the cells under the given object
																																If 'insert' is true, object is being added
																																If 'insert' is false, object is being removed */
	void classifyFence( Object *obj, Bool insert );	/** Classify the cells under the given fence object. */
	void classifyUnitFootprint( Object *obj, Bool insert, Bool remove, Bool update );	/** Classify the cells under the given object If 'insert' is true, object is being added */
	/// Convert world coordinate to array index
	void worldToGrid( const Coord3D *pos, ICoord2D *cellIndex );

	Bool evaluateCell(PathfindCell* newCell, PathfindCell *parentCell,
									const LocomotorSet& locomotorSet,
									 Bool centerInCell, Int radius,
									 const Object *obj, Int attackDistance);

	Path *buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Bool blocked );	///< Work backwards from goal cell to construct final path
	Path *buildGroundPath( Bool isCrusher,const Coord3D *fromPos, PathfindCell *goalCell,
		Bool center, Int pathDiameter );	///< Work backwards from goal cell to construct final path
	Path *buildHierarchicalPath( const Coord3D *fromPos, PathfindCell *goalCell);	///< Work backwards from goal cell to construct final path

	void  prependCells( Path *path, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center ); ///< Add pathfind cells to a path.

	void debugShowSearch( Bool pathFound );				///< Show all cells touched in the last search
	static LocomotorSurfaceTypeMask validLocomotorSurfacesForCellType(PathfindCell::CellType t);

	void checkChangeLayers(PathfindCell *parentCell);

	bool checkCellOutsideExtents(ICoord2D& cell);

#if defined(RTS_DEBUG)
	void doDebugIcons() ;
#endif

private:
	/// This uses WAY too much memory.  Should at least be array of pointers to cells w/ many fewer cells
	PathfindCell *m_blockOfMapCells;		///< Pathfinding map - contains iconic representation of the map
	PathfindCell **m_map;		///< Pathfinding map indexes - contains matrix indexing into the map.
	IRegion2D m_extent;														///< Grid extent limits
	IRegion2D m_logicalExtent;										///< Logical grid extent limits

	PathfindCellList m_openList;									///< Cells ready to be explored
	PathfindCellList m_closedList;								///< Cells already explored

	Bool m_isMapReady;														///< True if all cells of map have been classified
	Bool m_isTunneling;														///< True if path started in an obstacle

	Int m_frameToShowObstacles;										///< Time to redraw obstacles.  For debug output.

	Coord3D debugPathPos;													///< Used for visual debugging
	Path *debugPath;															///< Used for visual debugging

	ObjectID m_ignoreObstacleID;									///< Ignore the given obstacle

	PathfindZoneManager m_zoneManager;						///< Handles the pathfind zones.

	PathfindLayer m_layers[LAYER_LAST+1];

	ObjectID			m_wallPieces[MAX_WALL_PIECES];
	Int						m_numWallPieces;
	Real					m_wallHeight;

	Int						m_moveAlliesDepth;


	// Pathfind queue, in two lines: human players' units are answered first
	// (Pathfinder_servePathQueues). Ported from Reforged v4.3.2.
	PathRequestRing	m_humanQueue;
	PathRequestRing	m_computerQueue;
	Int						m_cumulativeCellsAllocated;
	Int						m_queueCellBudget;		///< this tick's cells for the queue (Pathfinder_queueCellBudget), set each tick, never saved

	/* The main cell search's state, kept here rather than on the stack so a search that
		runs out of the queue's cells for the tick can stop and carry on from the same
		cell next tick. At most one is ever stopped: it belongs to the unit at the head
		of its line, which keeps that place until the search ends, so requests are still
		answered in the order they came. Its cells stay on m_openList and m_closedList,
		so any other search first settles it and keeps the answer for the unit's next
		turn. Never saved: a loaded game starts that unit's search over. */
	struct ResumableSearch
	{
		ObjectID owner;					///< the unit a stopped search belongs to, INVALID_ID when none
		Bool done;						///< another search finished it, and result is the answer
		Bool claimed;					///< the owner's turn in the queue carried it on or took the answer
		Path *result;
		Coord3D from, rawTo, to;
		PathfindCell *goalCell, *parentCell, *closestCell;
		Real closestDistanceSqr;
		ICoord2D startCellNdx, goalCellNdx;
		Int radius;
		Bool centerInCell, isHuman;
		Int cellCount;					///< cells taken so far, all ticks together
		Int credited;					///< of those, already charged to earlier ticks' budgets
		Bool isTunneling;
		ObjectID ignoreObstacleID;
	};
	ResumableSearch m_search;
	FlowFieldEngine *m_flowField;							///< Shared flow fields (Reforged v5.0.0); null only before construction finishes.
	UnsignedByte *m_clearance;									///< Chamfer distance to the nearest impassable cell, column-major [x*h+y].
	Bool m_clearanceDirty;										///< A structure changed; rebuild when the throttle allows.
	UnsignedInt m_clearanceFrame;							///< Logic frame the last clearance rebuild ran on.
	UnsignedInt m_flowStatHits;									///< Last engine counters folded into GXTrace::PathStats (perf only).
	UnsignedInt m_flowStatMisses;
	UnsignedInt m_flowStatWork;
	ObjectID		m_queueOwnerID;		///< the unit whose turn in the queue is running, INVALID_ID outside it


#if RTS_ZEROHOUR && RETAIL_COMPATIBLE_CRC
public:
	Bool					m_classifyFenceZeroInit;
#endif
};


inline void Pathfinder::setIgnoreObstacleID( ObjectID objID )
{
	m_ignoreObstacleID = objID;
}

inline void Pathfinder::worldToGrid( const Coord3D *pos, ICoord2D *cellIndex )
{
	cellIndex->x = REAL_TO_INT(pos->x/PATHFIND_CELL_SIZE);
	cellIndex->y = REAL_TO_INT(pos->y/PATHFIND_CELL_SIZE);
}

inline Bool Pathfinder::validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, Int x, Int y )
{
	return validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), getCell( layer, x, y ) );
}

inline Bool Pathfinder::validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, const Coord3D *pos )
{

	Int x = REAL_TO_INT(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT(pos->y/PATHFIND_CELL_SIZE);

	return validMovementPosition( isCrusher, layer, locomotorSet, x, y );
}

inline const Coord3D *Pathfinder::getDebugPathPosition()
{
	return &debugPathPos;
}

inline void Pathfinder::setDebugPathPosition( const Coord3D *pos )
{
	debugPathPos = *pos;
}

inline Path *Pathfinder::getDebugPath()
{
	return debugPath;
}

inline void Pathfinder::addObjectToPathfindMap( class Object *obj )
{
	classifyObjectFootprint( obj, true );
}

inline void Pathfinder::removeObjectFromPathfindMap( class Object *obj )
{
	classifyObjectFootprint( obj, false );
}

inline PathfindCell *Pathfinder::getCell( PathfindLayerEnum layer, Int x, Int y )
{
	if (x >= m_extent.lo.x && x <= m_extent.hi.x &&
		y >= m_extent.lo.y && y <= m_extent.hi.y)
	{
		PathfindCell *cell = nullptr;
		if (layer > LAYER_GROUND && layer <= LAYER_LAST)
		{
			cell = m_layers[layer].getCell(x, y);
			if (cell)
				return cell;
		}
		return &m_map[x][y];
	}
	else
	{
		return nullptr;
	}
}

inline PathfindCell *Pathfinder::getCell( PathfindLayerEnum layer, const Coord3D *pos )
{
	ICoord2D cell;
	Bool overflow = worldToCell( pos, &cell );
	if (overflow) return nullptr;
	return getCell( layer, cell.x, cell.y );
}

inline PathfindCell *Pathfinder::getClippedCell( PathfindLayerEnum layer, const Coord3D *pos)
{
	ICoord2D cell;
	worldToCell( pos, &cell );
	return getCell( layer, cell.x, cell.y );
}

inline Bool Pathfinder::worldToCell( const Coord3D *pos, ICoord2D *cell )
{
	cell->x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	cell->y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);
	Bool overflow = false;
	if (cell->x < m_extent.lo.x) {overflow = true; cell->x = m_extent.lo.x;}
	if (cell->y < m_extent.lo.y) {overflow = true; cell->y = m_extent.lo.y;}
	if (cell->x > m_extent.hi.x) {overflow = true; cell->x = m_extent.hi.x;}
	if (cell->y > m_extent.hi.y) {overflow = true; cell->y = m_extent.hi.y;}
	return overflow;
}

