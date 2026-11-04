from functools import partial
import pygame
import math
import sys

class Vec2D:
    def __init__(self, x, y):
        """
        Initializes a 2D vector with x and y components.
        """
        self.x = x
        self.y = y

    def __str__(self):
        """
        Provides a human-readable string representation of the vector.
        """
        return f"Vec2D({self.x}, {self.y})"

    def __repr__(self):
        """
        Provides an unambiguous string representation for debugging.
        """
        return f"Vec2D({self.x}, {self.y})"
    
    def tuple(self):
        return (self.x, self.y)

    def __add__(self, other):
        """
        Vector addition: self + other.
        """
        if isinstance(other, Vec2D):
            return Vec2D(self.x + other.x, self.y + other.y)
        elif isinstance(other, (int, float)):
            return Vec2D(self.x + other, self.y + other)
        else:
            raise TypeError("Unsupported operand type for +: 'Vec2D' and " + str(type(other)))

    def __sub__(self, other):
        """
        Vector subtraction: self - other.
        """
        if isinstance(other, Vec2D):
            return Vec2D(self.x - other.x, self.y - other.y)
        elif isinstance(other, (int, float)):
            return Vec2D(self.x - other, self.y - other)
        else:
            raise TypeError("Unsupported operand type for -: 'Vec2D' and " + str(type(other)))

    def __mul__(self, scalar):
        """
        Scalar multiplication: self * scalar.
        """
        if isinstance(scalar, (int, float)):
            return Vec2D(self.x * scalar, self.y * scalar)
        else:
            raise TypeError("Unsupported operand type for *: 'Vec2D' and " + str(type(scalar)))

    def __rmul__(self, scalar):
        """
        Scalar multiplication (reversed): scalar * self.
        """
        return self.__mul__(scalar)

    def __truediv__(self, scalar):
        """
        Scalar division: self / scalar.
        """
        if isinstance(scalar, (int, float)):
            return Vec2D(self.x / scalar, self.y / scalar)
        else:
            raise TypeError("Unsupported operand type for /: 'Vec2D' and " + str(type(scalar)))

    def magnitude(self):
        """
        Calculates the magnitude (length) of the vector.
        """
        return math.sqrt(self.x**2 + self.y**2)

    def normalize(self):
        """
        Returns a new unit vector in the same direction.
        """
        mag = self.magnitude()
        if mag == 0:
            return Vec2D(0, 0)  # Handle zero vector case
        return Vec2D(self.x / mag, self.y / mag)

    def dot(self, other):
        """
        Calculates the dot product with another vector.
        """
        if isinstance(other, Vec2D):
            return self.x * other.x + self.y * other.y
        else:
            raise TypeError("Unsupported operand type for dot product: 'Vec2D' and " + str(type(other)))
    

# Initialize Pygame
pygame.init()

# Constants
WINDOW_DIM = Vec2D(700, 900)
SCALE = 100
ORIGIN = Vec2D(0, 0)

BALL_COLOR = (64, 128, 255)
BLOCK_COLOR = (160, 32, 240)
COLLISION_COLOR = (0, 128, 0)
LINE_WIDTH = 2
POINT_RADIUS = 0.05
BG_COLOR = (32, 32, 32)

ball_pos = Vec2D(3.5, 2)
ball_dir = Vec2D(0, 1)
block_pos = Vec2D(3.5, 6)
block_width = 0.9
ball_radius = 0.15

# Coordinate System
def window_to_view(window_dim: Vec2D,
                   scale: float,
                   origin: Vec2D
                   ) -> Vec2D:
    def inner(window_vec: Vec2D
              ) -> Vec2D:
        return Vec2D(window_vec.x*(window_dim.x/scale)/window_dim.x+origin.x, (window_dim.y/scale)+origin.y-window_vec.y*(window_dim.y/scale)/window_dim.y)
    return inner
view_vec = window_to_view(WINDOW_DIM,
                          SCALE,
                          ORIGIN)
def view_to_window(window_dim: Vec2D,
                   scale: float,
                   origin: Vec2D
                   ) -> Vec2D:
    def inner(view_vec: Vec2D
              ) -> Vec2D:
        return Vec2D(int((view_vec.x-origin.x)*window_dim.x/(window_dim.x/scale)), int(((window_dim.y/scale)+origin.y-view_vec.y)*window_dim.y/(window_dim.y/scale)))
    return inner
window_vec = view_to_window(WINDOW_DIM,
                            SCALE,
                            ORIGIN)

def compute_collision(
    P: Vec2D,
    U: Vec2D,
    B: Vec2D,
    w: float,
    r: float
    ) -> tuple[Vec2D, Vec2D]:
    # Normalize U
    U_mag_squared = U.x**2 + U.y**2
    if U_mag_squared != 1:
        U /= math.sqrt(U_mag_squared)
    
    if (P.y < B.y-(w/2+r) and U.y < 0) or (P.x < B.x-(w/2+r) and U.x < 0) or (P.y > B.y+(w/2+r) and U.y > 0) or (P.x > B.x+(w/2+r) and U.x > 0):
        return None, None
    
    if U.x == 0 and U.y == 0:
        raise ValueError
    elif U.x == 0:  # Trivial vertical trajectory
        if abs(P.x - B.x) < w/2 + r:  # Any collision
            if P.y < B.y:  # Above case
                if P.x - B.x > w/2:  # c1 collision
                    a = (P.x-(B.x+w/2))/r
                    return Vec2D(P.x, ((B.y-w/2)-math.sqrt(r**2-(P.x-(B.x+w/2))**2))), Vec2D(2*a*math.sqrt(1-a**2), 2*a**2-1)
                elif P.x - B.x < -w/2:  # c2 collision
                    a = (P.x-(B.x-w/2))/r
                    return Vec2D(P.x, ((B.y-w/2)-math.sqrt(r**2-(P.x-(B.x-w/2))**2))), Vec2D(2*a*math.sqrt(1-a**2), 2*a**2-1)
                else:  # e1 collision
                    return Vec2D(P.x, (B.y-w/2-r)), Vec2D(0, -1)
            else:  # Below case
                if P.x - B.x < -w/2:  # c3 collision
                    a = (P.x-(B.x-w/2))/r
                    return Vec2D(P.x, ((B.y+w/2)+math.sqrt(r**2-(P.x-(B.x-w/2))**2))), Vec2D(2*a*math.sqrt(1-a**2), 1-2*a**2)
                elif P.x - B.x > w/2:  # c4 collision
                    a = (P.x-(B.x+w/2))/r
                    return Vec2D(P.x, ((B.y+w/2)+math.sqrt(r**2-(P.x-(B.x+w/2))**2))), Vec2D(2*a*math.sqrt(1-a**2), 1-2*a**2)
                else:  # e3 collision
                    return Vec2D(P.x, (B.y+w/2+r)), Vec2D(0, 1)
    elif U.y == 0:  # Trivial horizontal trajectory
        if abs(P.y - B.y) < w/2 + r:  # Any collision
            if P.x > B.x:  # Right case
                if P.y - B.y < -w/2:  # c1 collision
                    a = (P.y-(B.y-w/2))/r
                    return Vec2D(((B.x+w/2)+math.sqrt(r**2-(P.y-(B.y-w/2))**2)), P.y), Vec2D(1-2*a**2, 2*a*math.sqrt(1-a**2))
                elif P.y - B.y > w/2:  # c4 collision
                    a = (P.y-(B.y+w/2))/r
                    return Vec2D(((B.x+w/2)+math.sqrt(r**2-(P.y-(B.y+w/2))**2)), P.y), Vec2D(1-2*a**2, 2*a*math.sqrt(1-a**2))
                else:  # e4 collision
                    return Vec2D((B.x+w/2+r), P.y), Vec2D(1, 0)
            else:  # Left case
                if P.y - B.y < -w/2:  # c2 collision
                    a = (P.y-(B.y-w/2))/r
                    return Vec2D(((B.x-w/2)-math.sqrt(r**2-(P.y-(B.y-w/2))**2)), P.y), Vec2D(2*a**2-1, 2*a*math.sqrt(1-a**2))
                elif P.y - B.y > w/2:  # c3 collision
                    a = (P.y-(B.y+w/2))/r
                    return Vec2D(((B.x-w/2)-math.sqrt(r**2-(P.y-(B.y+w/2))**2)), P.y), Vec2D(2*a**2-1, 2*a*math.sqrt(1-a**2))
                else:  # e2 collision
                    return Vec2D((B.x-w/2-r), P.y), Vec2D(-1, 0)
    else:  # Non-trivial trajectory
        m = U.y/U.x
        # Check Edges
        top_y = B.y-w/2-r
        left_x = B.x-w/2-r
        bottom_y = B.y+w/2+r
        right_x = B.x+w/2+r
        if P.y < top_y:  # e1 is not backface
            x = P.x + (top_y-P.y)/m
            if abs(x-B.x) < w/2:  # e1 collision
                return Vec2D(x, top_y), Vec2D(U.x, -U.y)
        if P.x < left_x:  # e2 is not backface
            y = P.y + (left_x-P.x)*m
            if abs(y-B.y) < w/2:  # e4 collision
                return Vec2D(left_x, y), Vec2D(-U.x, U.y)
        if P.y > bottom_y:  # e3 is not backface
            x = P.x + (bottom_y-P.y)/m
            if abs(x-B.x) < w/2:  # e3 collision
                return Vec2D(x, bottom_y), Vec2D(U.x, -U.y)
        if P.x > right_x:  # e4 is not backface
            y = P.y + (right_x-P.x)*m
            if abs(y-B.y) < w/2:  # e4 collision
                return Vec2D(right_x, y), Vec2D(-U.x, U.y)
        # Check Corners
        c1_checked = False
        c2_checked = False
        c3_checked = False
        c4_checked = False
        sgn = 1 if U.x > 0 else -1
        if P.y <= B.y - w/2 and P.x >= B.x + w/2:  # c1 is priority
            discriminant = (m**2+1)*r**2 - (m*(B.x+w/2)-(m*P.x-P.y+(B.y-w/2)))**2
            if discriminant >= 0:  # c1 collision
                x = (((B.x+w/2)+m*(m*P.x-P.y+(B.y-w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                a = x-(B.x+w/2)
                b = r**2*math.sqrt(m**2+1)
                return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)+2*m*a*math.sqrt(r**2-a**2))/b, sgn*(-m*(r**2-2*a**2)+2*a*math.sqrt(r**2-a**2))/b)
            c1_checked = True
        if P.y <= B.y - w/2 and P.x <= B.x - w/2:  # c2 is priority
            discriminant = (m**2+1)*r**2 - (m*(B.x-w/2)-(m*P.x-P.y+(B.y-w/2)))**2
            if discriminant >= 0:  # c2 collision
                x = (((B.x-w/2)+m*(m*P.x-P.y+(B.y-w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                a = x-(B.x-w/2)
                b = r**2*math.sqrt(m**2+1)
                return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)+2*m*a*math.sqrt(r**2-a**2))/b, sgn*(-m*(r**2-2*a**2)+2*a*math.sqrt(r**2-a**2))/b)
            c2_checked = True
        if P.y >= B.y + w/2 and P.x <= B.x - w/2:  # c3 is priority
            discriminant = (m**2+1)*r**2 - (m*(B.x-w/2)-(m*P.x-P.y+(B.y+w/2)))**2
            if discriminant >= 0:  # c3 collision
                x = (((B.x-w/2)+m*(m*P.x-P.y+(B.y+w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                a = x-(B.x-w/2)
                b = r**2*math.sqrt(m**2+1)
                return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)-2*m*a*math.sqrt(r**2-a**2))/b, sgn*(-m*(r**2-2*a**2)-2*a*math.sqrt(r**2-a**2))/b)
            c3_checked = True
        if P.y >= B.y + w/2 and P.x >= B.x + w/2:  # c4 is priority
            discriminant = (m**2+1)*r**2 - (m*(B.x+w/2)-(m*P.x-P.y+(B.y+w/2)))**2
            if discriminant >= 0:  # c1 collision
                x = (((B.x+w/2)+m*(m*P.x-P.y+(B.y+w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                a = x-(B.x+w/2)
                b = r**2*math.sqrt(m**2+1)
                return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)-2*m*a*math.sqrt(r**2-a**2))/b, sgn*(-m*(r**2-2*a**2)-2*a*math.sqrt(r**2-a**2))/b)
            c4_checked = True
        if not c1_checked:
            if P.y < B.y - w/2 - r or P.x > B.x + w/2 + r:
                discriminant = (m**2+1)*r**2 - (m*(B.x+w/2)-(m*P.x-P.y+(B.y-w/2)))**2
                if discriminant >= 0:  # c1 collision
                    x = (((B.x+w/2)+m*(m*P.x-P.y+(B.y-w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                    a = x-(B.x+w/2)
                    b = r**2*math.sqrt(m**2+1)
                    return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)+2*m*a*math.sqrt(r**2-a**2))/b, sgn*(2*a*math.sqrt(r**2-a**2)-m*(r**2-2*a**2))/b)
        if not c2_checked:
            if P.y < B.y - w/2 - r or P.x < B.x - w/2 - r:
                discriminant = (m**2+1)*r**2 - (m*(B.x-w/2)-(m*P.x-P.y+(B.y-w/2)))**2
                if discriminant >= 0:  # c2 collision
                    x = (((B.x-w/2)+m*(m*P.x-P.y+(B.y-w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                    a = x-(B.x-w/2)
                    b = r**2*math.sqrt(m**2+1)
                    return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)+2*m*a*math.sqrt(r**2-a**2))/b, sgn*(2*a*math.sqrt(r**2-a**2)-m*(r**2-2*a**2))/b)
        if not c3_checked:
            if P.y > B.y + w/2 + r or P.x < B.x - w/2 - r:
                discriminant = (m**2+1)*r**2 - (m*(B.x-w/2)-(m*P.x-P.y+(B.y+w/2)))**2
                if discriminant >= 0:  # c3 collision
                    x = (((B.x-w/2)+m*(m*P.x-P.y+(B.y+w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                    a = x-(B.x-w/2)
                    b = r**2*math.sqrt(m**2+1)
                    return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)-2*m*a*math.sqrt(r**2-a**2))/b, -sgn*(2*a*math.sqrt(r**2-a**2)+m*(r**2-2*a**2))/b)
        if not c4_checked:
            if P.y > B.y + w/2 + r or P.x > B.x + w/2 + r:
                discriminant = (m**2+1)*r**2 - (m*(B.x+w/2)-(m*P.x-P.y+(B.y+w/2)))**2
                if discriminant >= 0:  # c1 collision
                    x = (((B.x+w/2)+m*(m*P.x-P.y+(B.y+w/2)))-sgn*math.sqrt(discriminant))/(m**2+1)
                    a = x-(B.x+w/2)
                    b = r**2*math.sqrt(m**2+1)
                    return Vec2D(x,m*(x-P.x)+P.y), Vec2D(sgn*((r**2-2*a**2)-2*m*a*math.sqrt(r**2-a**2))/b, -sgn*(2*a*math.sqrt(r**2-a**2)+m*(r**2-2*a**2))/b)
    return None, None

# Setup screen
screen = pygame.display.set_mode(WINDOW_DIM.tuple())
pygame.display.set_caption("Collision prototype")
# Dragging state
dragging_ball_pos = False
dragging_ball_dir = False
# Main loop
clock = pygame.time.Clock()
while True:
    screen.fill(BG_COLOR)

    # Draw Ball
    pygame.draw.circle(screen, BALL_COLOR, window_vec(ball_pos).tuple(), ball_radius*SCALE)
    pygame.draw.circle(screen, BALL_COLOR, window_vec(ball_pos+ball_dir).tuple(), POINT_RADIUS*SCALE)
    pygame.draw.line(screen, BALL_COLOR, window_vec(ball_pos).tuple(), window_vec(ball_pos+ball_dir).tuple(), width=LINE_WIDTH)
    # Draw Block
    pygame.draw.rect(screen, BLOCK_COLOR, (*(window_vec(block_pos)-block_width*SCALE/2).tuple(), block_width*SCALE, block_width*SCALE))
    # pygame.draw.line(screen, BLOCK_COLOR, (block_pos.x - block_width//2, block_pos.y - block_width//2 - ball_radius), (block_pos.x + block_width//2, block_pos.y - block_width//2 - ball_radius), width=LINE_WIDTH)
    # pygame.draw.line(screen, BLOCK_COLOR, (block_pos.x - block_width//2 - ball_radius, block_pos.y - block_width//2), (block_pos.x - block_width//2 - ball_radius, block_pos.y + block_width//2), width=LINE_WIDTH)
    # pygame.draw.line(screen, BLOCK_COLOR, (block_pos.x - block_width//2, block_pos.y + block_width//2 + ball_radius), (block_pos.x + block_width//2, block_pos.y + block_width//2 + ball_radius), width=LINE_WIDTH)
    # pygame.draw.line(screen, BLOCK_COLOR, (block_pos.x + block_width//2 + ball_radius, block_pos.y - block_width//2), (block_pos.x + block_width//2 + ball_radius, block_pos.y + block_width//2), width=LINE_WIDTH)
    # pygame.draw.circle(screen, BLOCK_COLOR, (block_pos.x + block_width//2, block_pos.y - block_width//2), ball_radius, width=LINE_WIDTH, draw_top_right=True)
    # pygame.draw.circle(screen, BLOCK_COLOR, (block_pos.x - block_width//2, block_pos.y - block_width//2), ball_radius, width=LINE_WIDTH, draw_top_left=True)
    # pygame.draw.circle(screen, BLOCK_COLOR, (block_pos.x - block_width//2, block_pos.y + block_width//2), ball_radius, width=LINE_WIDTH, draw_bottom_left=True)
    # pygame.draw.circle(screen, BLOCK_COLOR, (block_pos.x + block_width//2, block_pos.y + block_width//2), ball_radius, width=LINE_WIDTH, draw_bottom_right=True)
    
    incident_pos, incident_dir = compute_collision(ball_pos,
                                                   ball_dir,
                                                   block_pos,
                                                   block_width,
                                                   ball_radius)
    # Draw Trajectory
    if incident_pos:
        pygame.draw.line(screen, BALL_COLOR, window_vec(ball_pos+ball_dir).tuple(), window_vec(incident_pos).tuple(), width=LINE_WIDTH)
        pygame.draw.circle(screen, BALL_COLOR, window_vec(incident_pos).tuple(), ball_radius*SCALE, width=LINE_WIDTH)
        pygame.draw.circle(screen, COLLISION_COLOR, window_vec(incident_pos).tuple(), POINT_RADIUS*SCALE)
    if incident_dir:
        pygame.draw.circle(screen, COLLISION_COLOR, window_vec(incident_pos+incident_dir).tuple(), POINT_RADIUS*SCALE)
        pygame.draw.line(screen, COLLISION_COLOR, window_vec(incident_pos).tuple(), window_vec(incident_pos+incident_dir).tuple(), width=LINE_WIDTH)
        


    for event in pygame.event.get():
        if event.type == pygame.QUIT:
            pygame.quit()
            sys.exit()

        elif event.type == pygame.MOUSEBUTTONDOWN:
            mouse_x, mouse_y = view_vec(Vec2D(*event.pos)).tuple()
            if (mouse_x - ball_pos.x) ** 2 + (mouse_y - ball_pos.y) ** 2 <= ball_radius ** 2:
                dragging_ball_pos = True
            if (mouse_x - (ball_pos.x+ball_dir.x)) ** 2 + (mouse_y - (ball_pos.y+ball_dir.y)) ** 2 <= POINT_RADIUS ** 2:
                dragging_ball_dir = True

        elif event.type == pygame.MOUSEBUTTONUP:
            dragging_ball_pos = False
            dragging_ball_dir = False

        elif event.type == pygame.MOUSEMOTION:
            event_view_pos = view_vec(Vec2D(*event.pos))
            if dragging_ball_pos:
                ball_pos = event_view_pos
            elif dragging_ball_dir:
                ball_dir = (event_view_pos-ball_pos).normalize()
                

    pygame.display.flip()
    clock.tick(60)